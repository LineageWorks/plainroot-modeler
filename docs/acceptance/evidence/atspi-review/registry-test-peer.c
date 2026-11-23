/* A private AT-SPI wire peer for the provider-independence check. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <systemd/sd-bus.h>

static const char root[] = "/org/a11y/atspi/accessible/root";
static const char registry[] = "org.a11y.atspi.Registry";

static int embed(sd_bus_message *message, void *data, sd_bus_error *error) {
  (void)error;
  const char *sender = sd_bus_message_get_sender(message);
  const char *name = NULL;
  const char *path = NULL;
  int result = sd_bus_message_read(message, "(so)", &name, &path);
  if (result < 0)
    return result;
  if (!sender || strcmp(name, sender) != 0 || strcmp(path, root) != 0)
    return -EINVAL;
  const char *service = NULL;
  result = sd_bus_get_unique_name(sd_bus_message_get_bus(message), &service);
  if (result < 0)
    return result;
  FILE *output = fopen(data, "w");
  if (!output)
    return -errno;
  const int written = fprintf(output, "%s\n", name);
  const int closed = fclose(output);
  if (written < 0 || closed != 0)
    return -EIO;
  return sd_bus_reply_method_return(message, "(so)", service, root);
}

static const sd_bus_vtable socket_methods[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Embed", "(so)", "(so)", embed, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END,
};

int main(int argc, char **argv) {
  if (argc != 2)
    return EXIT_FAILURE;
  sd_bus *connection = NULL;
  int result = sd_bus_open_user(&connection);
  if (result >= 0)
    result = sd_bus_add_object_vtable(connection, NULL, root,
        "org.a11y.atspi.Socket", socket_methods, argv[1]);
  if (result >= 0)
    result = sd_bus_request_name(connection, registry, 0);
  while (result >= 0) {
    result = sd_bus_process(connection, NULL);
    if (result == 0)
      result = sd_bus_wait(connection, UINT64_MAX);
  }
  sd_bus_close_unref(connection);
  fprintf(stderr, "AT-SPI test peer stopped: %s\n", strerror(-result));
  return EXIT_FAILURE;
}
