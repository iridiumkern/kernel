#include <stdio.h>

namespace log {
    void debug(const char* str) {
        printf("[DEBUG] %s", str);
    }

    void info(const char* str) {
        printf("[INFO] %s", str);
    }

    void warn(const char* str) {
        printf("[WARN] %s", str);
    }

    void error(const char* str) {
        printf("[ERROR] %s", str);
    }

    void criterror(const char* str) {
        printf("[CRIT] %s", str);
	    for(;;);
    }
}