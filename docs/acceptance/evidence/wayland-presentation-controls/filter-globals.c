#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-client.h>

static int hidden_global(const char *name)
{
    const char *filter = getenv("PLAINROOT_DIAGNOSTIC_HIDE_WL_GLOBALS");
    if (filter == NULL)
        return 0;
    const size_t length = strlen(name);
    for (const char *word = filter; *word != '\0';) {
        const size_t word_length = strcspn(word, ",");
        if (word_length == length && strncmp(word, name, length) == 0)
            return 1;
        word += word_length;
        if (*word == ',')
            ++word;
    }
    return 0;
}

static int dispatch_registry(const void *implementation, void *target,
                             uint32_t opcode, const struct wl_message *message,
                             union wl_argument *args)
{
    (void)opcode;
    const struct wl_registry_listener *listener = implementation;
    struct wl_registry *registry = target;
    void *data = wl_proxy_get_user_data(target);

    if (strcmp(message->name, "global") == 0) {
        if (listener->global != NULL && !hidden_global(args[1].s))
            listener->global(data, registry, args[0].u, args[1].s, args[2].u);
    } else if (strcmp(message->name, "global_remove") == 0 && listener->global_remove != NULL) {
        listener->global_remove(data, registry, args[0].u);
    }
    return 0;
}

int wl_proxy_add_listener(struct wl_proxy *proxy, void (**implementation)(void), void *data)
{
    typedef int (*add_listener)(struct wl_proxy *, void (**)(void), void *);
    add_listener next = (add_listener)dlsym(RTLD_NEXT, "wl_proxy_add_listener");
    if (getenv("PLAINROOT_DIAGNOSTIC_HIDE_WL_GLOBALS") != NULL &&
        strcmp(wl_proxy_get_class(proxy), "wl_registry") == 0)
        return wl_proxy_add_dispatcher(proxy, dispatch_registry, implementation, data);
    return next(proxy, implementation, data);
}
