#ifndef DESKICON_H
#define DESKICON_H

#include <stddef.h>

/* Icon fallback for clients that do not publish _NET_WM_ICON.
 *
 * deskicon_find() walks the given freedesktop application directories,
 * matches a .desktop entry against an X11 client's WM_CLASS class/instance
 * and resolves the entry's Icon= key. Entries are matched by StartupWMClass
 * first (across all application directories), then by the .desktop file id,
 * both case-insensitively.
 *
 * An absolute Icon= is used as-is when it names a readable file. A named
 * icon is looked up in src->theme (then its Inherits chain, then hicolor)
 * under the given icon roots, preferring the smallest size that still covers
 * src->size and falling back to the largest smaller one; symbolic icons are
 * ignored. Plain pixmap directories next to the icon roots are the last
 * resort. Size <= 0 disables named-icon resolution.
 *
 * deskicon_lookup() is deskicon_find() over the XDG application/icon dirs.
 * Its theme argument is the caller's authoritative theme (XSettings); when it
 * is NULL or empty the GTK settings files are read instead (default hicolor).
 * Results are cached per class, instance, size and theme so focus changes do
 * not rescan the directories. The cache also stores misses;
 * deskicon_clear_cache() drops it and re-reads the settings files. */

typedef struct {
  const char *const *apps; /* application dirs, local first */
  int napps;
  const char *const *icons; /* icon roots, local first */
  int nicons;
  const char *theme; /* preferred icon theme, NULL for none */
  int size;          /* target icon size in px, <= 0 disables named icons */
} DeskiconSource;

int deskicon_find(const DeskiconSource *src, const char *class,
                  const char *instance, char *path, size_t pathlen);
int deskicon_lookup(const char *class, const char *instance, int size,
                    const char *theme, char *path, size_t pathlen);
void deskicon_clear_cache(void);

#endif
