/* iOS replacements for framework desktop helpers that spawn processes.
 * iOS apps are a single process: there is no shell chooser to popen()
 * (launcher_picker.c) and no helper executable to fork/exec
 * (content_helper.cpp). ROM import on iOS goes through the Files app /
 * Documents directory instead, so the picker simply reports "none". */
#include <stddef.h>

int snesrecomp_pick_rom_file(char *out, size_t max_len) {
  if (out && max_len > 0) out[0] = '\0';
  return 0;
}
