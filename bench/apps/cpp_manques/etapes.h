/* Commun à main.cpp et à statiques.cpp : le journal des étapes, et un objet qui y note sa construction et sa destruction. */
extern "C" void text(const char* s);

/* Une étape de plus : elle doit être la suivante de la liste de main.cpp. */
void step(const char* kind, const char* name);

struct object {
	const char* name;
	object(const char* n) : name(n) { step("constructeur", name); }
	~object() { step("destructeur", name); }
};
