#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <inttypes.h>

#include "app.h"
#include "elf.h"

#define _APP_HEAP 0x81000000 // The memory of the firmware begins there on the A320: an application must end before it.



elf_symbol_table* _sym = NULL;
app*              _app = NULL;



bool _label_fix(char* inLabel) {
	uintptr_t i;
	for(i = 0; (isalnum((unsigned char)inLabel[i]) || (inLabel[i] == '_')); i++);
	inLabel[i] = '\0';
	return (i > 0);
}

void _import(const char* inName) {
	uint32_t tempOffset = elf_symbol_table_find_offset(_sym, inName);
	if(tempOffset == 0)
		return;
	//printf("Imported %s at 0x%"PRIX32"\n", inName, tempOffset);
	app_import_add(_app, inName, tempOffset);
}

void _export(const char* inName) {
	uint32_t tempOffset = elf_symbol_table_find_offset(_sym, inName);
	if(tempOffset == 0)
		return;
	//printf("Exported %s at 0x%"PRIX32"\n", inName, tempOffset);
	app_export_add(_app, inName, tempOffset);
}

// Stores a file in the application, under its name without its folder.
bool _resource(const char* inPath) {
	const char* tempName = inPath;
	uintptr_t i;
	for(i = 0; inPath[i] != '\0'; i++) {
		if((inPath[i] == '\\') || (inPath[i] == '/'))
			tempName = &inPath[i + 1];
	}

	FILE* tempFile = fopen(inPath, "rb");
	if(tempFile == NULL) {
		printf("Error: Couldn't open \"%s\".\n", inPath);
		return false;
	}
	fseek(tempFile, 0, SEEK_END);
	long tempSize = ftell(tempFile);
	fseek(tempFile, 0, SEEK_SET);

	uint8_t* tempData = NULL;
	if((tempSize >= 0) && (tempSize < 0x7FFFFFFF)) // This is what a folder has on some systems.
		tempData = (uint8_t*)malloc(tempSize + 1); // The file may be empty.
	bool tempOk = ((tempData != NULL) && (fread(tempData, 1, tempSize, tempFile) == (size_t)tempSize));
	fclose(tempFile);
	if(!tempOk) {
		printf("Error: Couldn't read \"%s\".\n", inPath);
		free(tempData);
		return false;
	}

	if(!app_resource_add(_app, tempName, tempData, tempSize)) {
		printf("Error: Couldn't add \"%s\", its name is too long or already used.\n", inPath);
		free(tempData);
		return false;
	}
	return true;
}



char* app_path = NULL;
char* app_name = NULL;

bool app_path_init(const char* inPath) {
	app_path = malloc(strlen(inPath) + 1);
	if(app_path == NULL)
		return false;
	app_path = strcpy(app_path, inPath);

	uintptr_t i;
	app_name = app_path;
	for(i = 0; inPath[i] != '\0'; i++) {
		if((inPath[i] == '\\') || (inPath[i] == '/'))
			app_name = &app_path[i + 1];
	}
	return true;
}

// Reads a list of functions, which is in the folder of this program. This folder is unknown if the program was found by the PATH.
bool _list_read(const char* inName, void (*inAdd)(const char*)) {
	char tempPath[1024];
	snprintf(tempPath, sizeof(tempPath), "%.*s%s", (int)(app_name - app_path), app_path, inName);
	FILE* tempFile = (app_name != app_path ? fopen(tempPath, "r") : NULL);
	if((tempFile == NULL) && (getenv("DINGOO_SDK") != NULL)) {
		snprintf(tempPath, sizeof(tempPath), "%s/tools/elf2app/%s", getenv("DINGOO_SDK"), inName);
		tempFile = fopen(tempPath, "r");
	}
	if(tempFile == NULL) {
		printf("Error: Couldn't find the list \"%s\". Run this program by its whole path, or set DINGOO_SDK.\n", inName);
		return false;
	}

	char tempLabel[256];
	while(fgets(tempLabel, sizeof(tempLabel), tempFile) != NULL) {
		if(_label_fix(tempLabel))
			inAdd(tempLabel);
	}
	fclose(tempFile);
	return true;
}

int main(int argc, char** argv) {
	if(!app_path_init(argv[0])) {
		printf("Error: Couldn't calculate application path/name.\n");
		return EXIT_FAILURE;
	}

	if(argc < 2) {
		printf("USAGE: %s <basename> [files to store in the application]\n", app_name);
		return EXIT_FAILURE;
	}

	if(strlen(argv[1]) > 200) { // For the commands below and those of elf.c.
		printf("Error: The path \"%s\" is too long.\n", argv[1]);
		return EXIT_FAILURE;
	}

	//printf("Status: Creating program binary.\n");
	char tempCommand[512];
	sprintf(tempCommand, "mipsel-linux-objcopy -O binary -j .dingoo \"%s.elf\" \"%s.bin\"", argv[1], argv[1]);
	if(system(tempCommand) != 0) {
		printf("Error: Couldn't create \"%s.bin\".\n", argv[1]);
		return EXIT_FAILURE;
	}

	//printf("Status: Reading program binary.\n");
	char tempPath[1024];
	sprintf(tempPath, "%s.bin", argv[1]);
	FILE* tempFile = fopen(tempPath, "rb");
	if(tempFile == NULL) {
		printf("Error: Couldn't open \"%s.bin\".\n", argv[1]);
		return EXIT_FAILURE;
	}
	fseek(tempFile, 0, SEEK_END);
	uintptr_t tempBodyLen = ftell(tempFile);
	fseek(tempFile, 0, SEEK_SET);
	uint8_t* tempBody = (uint8_t*)malloc(tempBodyLen);
	if(tempBody == NULL) {
		printf("Error: Couldn't allocate memory of binary data, out of memory.\n");
		fclose(tempFile);
		return EXIT_FAILURE;
	}
	bool tempRead = (fread(tempBody, 1, tempBodyLen, tempFile) == tempBodyLen);
	fclose(tempFile);
	if(!tempRead) {
		printf("Error: Couldn't read \"%s.bin\".\n", argv[1]);
		free(tempBody);
		return EXIT_FAILURE;
	}

	//printf("Status: Reading elf symbol table.\n");
	sprintf(tempPath, "%s.elf", argv[1]);
	_sym = elf_symbol_table_read(tempPath);
	if((_sym == NULL) || (elf_symbol_table_find_offset(_sym, "dl_main") == 0)) {
		printf("Error: Couldn't read elf symbol table.\n");
		elf_symbol_table_delete(_sym);
		free(tempBody);
		return EXIT_FAILURE;
	}


	// The firmware loads the application at the address which the script of the linker gives to it.
	uint32_t tempOrigin = 0x80A00000, tempBSS = 0, tempUnused;
	elf_section_find(argv[1], ".dingoo", &tempUnused, &tempOrigin);
	elf_section_find(argv[1], ".bss", &tempBSS, &tempUnused);

	uint32_t tempRoom = (_APP_HEAP - tempOrigin); // On the A320.
	if((tempOrigin < _APP_HEAP) && ((tempBodyLen + tempBSS) > tempRoom)) {
		printf("Warning: \"%s\" needs %" PRIu32 " bytes of memory, and has %" PRIu32 " on the A320.\n", argv[1],
			(uint32_t)(tempBodyLen + tempBSS), tempRoom);
		printf("Use malloc() for its largest arrays%s.\n", (tempRoom < 0x900000 ? ", or link it with dingoo-large.xn instead of dingoo.xn" : ""));
	}

	//printf("Status: Creating app structure.\n");
	_app = app_create(tempBody, tempBodyLen, tempOrigin, elf_symbol_table_find_offset(_sym, "dl_main"), tempBSS);
	if(_app == NULL) {
		printf("Error: Couldn't create app struct.\n");
		free(tempBody);
		elf_symbol_table_delete(_sym);
		return EXIT_FAILURE;
	}

	//printf("Status: Reading import and export lists.\n");
	bool tempOk = (_list_read("import", _import) && _list_read("export", _export));
	elf_symbol_table_delete(_sym);
	if(!tempOk) {
		app_delete(_app);
		return EXIT_FAILURE;
	}

	//printf("Status: Reading resources.\n");
	int i;
	for(i = 2; i < argc; i++) {
		if(!_resource(argv[i])) {
			app_delete(_app);
			return EXIT_FAILURE;
		}
	}

	//printf("Status: Writing app file.\n");
	sprintf(tempPath, "%s.app", argv[1]);
	if(!app_save(_app, tempPath)) {
		printf("Error: Couldn't save app file.\n");
		app_delete(_app);
		return EXIT_FAILURE;
	}

	app_delete(_app);

	return EXIT_SUCCESS;
}



