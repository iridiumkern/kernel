#include <stdio.h>

namespace log {
    void debug(const char* str) {
        printf("[DEBUG] %s\n", str);
    }

    void info(const char* str) {
        printf("[INFO] %s\n", str);
    }

    void warn(const char* str) {
        printf("[WARN] %s\n", str);
    }

    void error(const char* str) {
        printf("[ERROR] %s\n", str);
    }

    void criterror(const char* str) {
        printf("[CRIT] %s\n", str);
	    for(;;);
    }
}