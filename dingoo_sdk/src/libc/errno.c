#include <errno.h>
#include <string.h>

int errno = 0;

int * __errno_location(void) {
  return &errno;
}

// Only the errors that the functions of the SDK can give.
__attribute__((weak)) char* strerror(int inError) {
	switch(inError) {
		case 0:       return "Success";
		case EACCES:  return "Permission denied";
		case EAGAIN:  return "Resource temporarily unavailable";
		case EBADF:   return "Bad file descriptor";
		case EBUSY:   return "Device or resource busy";
		case EDEADLK: return "Resource deadlock avoided";
		case EDOM:    return "Numerical argument out of domain";
		case EEXIST:  return "File exists";
		case EINVAL:  return "Invalid argument";
		case EIO:     return "Input/output error";
		case ENOENT:  return "No such file or directory";
		case ENAMETOOLONG: return "File name too long";
		case ENOMEM:  return "Cannot allocate memory";
		case ENOSYS:  return "Function not implemented";
		case ENOTDIR: return "Not a directory";
		case ENOTTY:  return "Inappropriate ioctl for device";
		case EPERM:   return "Operation not permitted";
		case ERANGE:  return "Numerical result out of range";
		case EROFS:   return "Read-only file system";
		case ESRCH:   return "No such process";
	}
	return "Unknown error";
}
