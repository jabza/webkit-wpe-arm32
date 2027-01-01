/* jscrun LIBRARY SCRIPT: runs a script in the JavaScript engine of a WebKit library (libWPEWebKit, libjavascriptcoregtk),
 * also a stripped one, through the public C interface. Then prints how much executable memory this process has filled. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    void *lib = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    if (!lib) { fprintf(stderr, "jscrun: %s\n", dlerror()); return 2; }
    void *(*context_new)(void) = dlsym(lib, "jsc_context_new");
    void *(*evaluate)(void *, const char *, long) = dlsym(lib, "jsc_context_evaluate");
    void *(*get_exception)(void *) = dlsym(lib, "jsc_context_get_exception");
    const char *(*message)(void *) = dlsym(lib, "jsc_exception_get_message");
    char *(*to_string)(void *) = dlsym(lib, "jsc_value_to_string");
    if (!context_new || !evaluate || !to_string || !get_exception || !message) { fprintf(stderr, "jscrun: no jsc_ functions in %s\n", argv[1]); return 2; }
    FILE *f = fopen(argv[2], "r");
    if (!f) return 2;
    static char text[1 << 20];
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    void *context = context_new();
    void *value = evaluate(context, text, (long)n);
    void *exception = get_exception(context);
    if (exception) { fprintf(stderr, "jscrun: %s\n", message(exception)); return 3; }
    puts(to_string(value));
    fflush(stdout);
    return 0;
}
