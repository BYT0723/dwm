#define _POSIX_C_SOURCE 200809L

#include "deskicon.h"

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define DESKICON_LINE 4096
#define DESKICON_PATH 1024
#define DESKICON_TMP 4096
#define DESKICON_MAXDIRS 16
#define DESKICON_MAXCACHE 64
#define DESKICON_MAXTHEMES 8
#define DESKICON_MAXDEPTH 6

typedef struct {
  char icon[DESKICON_PATH];
  char wmclass[256];
  int have_icon;
  int have_wmclass;
} Entry;

typedef struct {
  char *key;
  char path[DESKICON_PATH];
  int found;
} CacheEntry;

/* best icon file seen while walking one theme */
typedef struct {
  const char *name;
  int target;
  long best;
  char path[DESKICON_PATH];
} ThemeFind;

static const char *const icon_exts[] = {".png", ".svg", ".xpm"};

static CacheEntry cache[DESKICON_MAXCACHE];
static int ncache;
static int cache_victim;

static char cached_theme[256];
static int theme_read;

/* join a/b with one slash, refusing to truncate */
static int path_join(char *dst, size_t len, const char *a, const char *b) {
  size_t al = strlen(a), bl = strlen(b);

  if (al + 1 + bl + 1 > len)
    return 0;
  memcpy(dst, a, al);
  dst[al] = '/';
  memcpy(dst + al + 1, b, bl + 1);
  return 1;
}

/* drop trailing whitespace, including the CR of CRLF desktop files */
static void rtrim(char *s) {
  size_t n = strlen(s);

  while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ' ||
                   s[n - 1] == '\t'))
    s[--n] = '\0';
}

/* skip leading whitespace */
static char *ltrim(char *s) {
  while (*s == ' ' || *s == '\t')
    s++;
  return s;
}

/* copy value, refusing to store a truncated one */
static int copy_value(char *dst, size_t len, const char *src) {
  size_t n = strlen(src);

  if (n + 1 > len)
    return 0;
  memcpy(dst, src, n + 1);
  return 1;
}

static int copy_path(const char *src, char *path, size_t pathlen) {
  size_t n = strlen(src);

  if (!path || pathlen == 0 || n + 1 > pathlen)
    return 0;
  memcpy(path, src, n + 1);
  return 1;
}

/* parse the [Desktop Entry] keys this fallback needs out of one file */
static void parse_entry(const char *file, Entry *e) {
  FILE *f = fopen(file, "r");
  char line[DESKICON_LINE];
  int in_group = 0;
  int skip = 0;

  memset(e, 0, sizeof *e);
  if (!f)
    return;
  while (fgets(line, sizeof line, f)) {
    size_t n = strlen(line);
    int complete = n > 0 && line[n - 1] == '\n';
    char *key, *value, *eq;

    if (skip) { /* drain the rest of an over-long line */
      if (complete)
        skip = 0;
      continue;
    }
    if (!complete && !feof(f)) {
      skip = 1;
      continue;
    }
    rtrim(line);
    if (line[0] == '\0' || line[0] == '#')
      continue;
    if (line[0] == '[') {
      in_group = strcmp(line, "[Desktop Entry]") == 0;
      continue;
    }
    if (!in_group)
      continue;
    eq = strchr(line, '=');
    if (!eq)
      continue;
    *eq = '\0';
    key = ltrim(line);
    value = ltrim(eq + 1);
    if (strcmp(key, "Icon") == 0) {
      e->have_icon = copy_value(e->icon, sizeof e->icon, value);
    } else if (strcmp(key, "StartupWMClass") == 0) {
      e->have_wmclass = copy_value(e->wmclass, sizeof e->wmclass, value);
    }
  }
  fclose(f);
}

static int is_desktop_name(const char *name) {
  size_t n = strlen(name);

  return n > 8 && strcasecmp(name + n - 8, ".desktop") == 0;
}

/* the .desktop id (basename without suffix) matches class or instance */
static int id_matches(const char *file, const char *class,
                      const char *instance) {
  const char *base = strrchr(file, '/');
  size_t n, idlen;
  char id[256];

  base = base ? base + 1 : file;
  n = strlen(base);
  if (n <= 8 || strcasecmp(base + n - 8, ".desktop") != 0)
    return 0;
  idlen = n - 8;
  if (idlen >= sizeof id)
    return 0;
  memcpy(id, base, idlen);
  id[idlen] = '\0';
  return strcasecmp(id, class) == 0 ||
         (instance && strcasecmp(id, instance) == 0);
}

static int wmclass_matches(Entry *e, const char *class, const char *instance) {
  return e->have_wmclass &&
         (strcasecmp(e->wmclass, class) == 0 ||
          (instance && strcasecmp(e->wmclass, instance) == 0));
}

static int ext_rank(const char *suffix) {
  int i;

  for (i = 0; i < 3; i++)
    if (strcasecmp(suffix, icon_exts[i]) == 0)
      return i;
  return -1;
}

/* rank of file when looked up as name; -1 when it does not match */
static int icon_file_match(const char *file, const char *name) {
  const char *ndot = strrchr(name, '.');
  const char *fdot = strrchr(file, '.');
  int want = ndot ? ext_rank(ndot) : -1;
  int have = fdot ? ext_rank(fdot) : -1;
  size_t nl;

  if (have < 0)
    return -1;
  if (want >= 0)
    return strcasecmp(file, name) == 0 ? have : -1;
  nl = strlen(name);
  if (strlen(file) != nl + strlen(icon_exts[have]))
    return -1;
  if (strncasecmp(file, name, nl) != 0 ||
      strcasecmp(file + nl, icon_exts[have]) != 0)
    return -1;
  return have;
}

/* px encoded in a theme path component: "48x48", "22", "16x16@2", "scalable";
   -1 for symbolic (skip), 0 when the component carries no size */
static int component_size(const char *comp) {
  char *end, *after;
  long v, w;
  int scale = 1;

  if (strcasecmp(comp, "scalable") == 0)
    return 4096;
  if (strcasecmp(comp, "symbolic") == 0)
    return -1;
  errno = 0;
  v = strtol(comp, &end, 10);
  if (end == comp || errno == ERANGE || v <= 0)
    return 0;
  if (*end == 'x') {
    errno = 0;
    w = strtol(end + 1, &after, 10);
    if (after == end + 1 || w <= 0 || errno == ERANGE)
      return 0;
    end = after;
    if (w < v)
      v = w;
  }
  if (*end == '@') {
    if (strcasecmp(end, "@2x") == 0 || strcmp(end, "@2") == 0)
      scale = 2;
    else
      return 0;
  } else if (*end != '\0') {
    return 0;
  }
  if (v <= 0 || v > INT_MAX / scale)
    return 0;
  return (int)(v * scale);
}

/* size encoded in a theme-relative dir ("22x22/apps", "apps/22"); -1 when the
   dir is symbolic, 0 when it carries no size */
static int rel_size(const char *rel) {
  char buf[512], *save = NULL, *p;
  int size = 0, cs;

  if (strlen(rel) >= sizeof buf)
    return 0;
  strcpy(buf, rel);
  p = strtok_r(buf, "/", &save);
  while (p) {
    cs = component_size(p);
    if (cs < 0)
      return -1;
    if (cs > 0)
      size = cs;
    p = strtok_r(NULL, "/", &save);
  }
  return size;
}

/* record one candidate if it beats what this theme already found */
static void note_icon(ThemeFind *tf, const char *path, const char *rel, int ext) {
  long score;
  int size = rel_size(rel);
  int isapps;
  size_t n;

  if (size < 0)
    return;
  if (access(path, R_OK) != 0)
    return;
  isapps = strstr(rel, "apps") != NULL;
  if (size > 0) {
    if (size >= tf->target)
      score = (long)(size - tf->target) * 10 + ext;
    else
      score = 1000000L + (long)(tf->target - size) * 10 + ext;
  } else {
    score = 2000000L + ext;
  }
  if (!isapps)
    score += 1;
  if (score < tf->best || (score == tf->best && strcmp(path, tf->path) < 0)) {
    n = strlen(path);
    if (n < sizeof tf->path) {
      memcpy(tf->path, path, n + 1);
      tf->best = score;
    }
  }
}

/* scan one theme directory (no recursion); rel is its path inside the theme */
static void scan_theme_dir(ThemeFind *tf, const char *dir, const char *rel) {
  DIR *d = opendir(dir);
  struct dirent *de;

  if (!d)
    return;
  while ((de = readdir(d)) != NULL) {
    char path[DESKICON_TMP];
    int ext;

    if (de->d_name[0] == '.')
      continue;
    ext = icon_file_match(de->d_name, tf->name);
    if (ext < 0)
      continue;
    if (!path_join(path, sizeof path, dir, de->d_name))
      continue;
    note_icon(tf, path, rel, ext);
  }
  closedir(d);
}

/* fallback for themes without a usable index.theme: bounded, no @2x/symbolic */
static void theme_walk(ThemeFind *tf, const char *dir, const char *rel,
                       int depth, int *budget) {
  DIR *d;
  struct dirent *de;

  if (depth > DESKICON_MAXDEPTH || *budget <= 0)
    return;
  d = opendir(dir);
  if (!d)
    return;
  while ((de = readdir(d)) != NULL) {
    char path[DESKICON_TMP], relpath[512];
    struct stat st;
    int cs, ext;
    size_t dl, nl, rl;

    if (--*budget <= 0)
      break;
    if (de->d_name[0] == '.' || strchr(de->d_name, '@') != NULL)
      continue;
    dl = strlen(dir);
    nl = strlen(de->d_name);
    if (dl + 1 + nl + 1 > sizeof path)
      continue;
    memcpy(path, dir, dl);
    path[dl] = '/';
    memcpy(path + dl + 1, de->d_name, nl + 1);
    if (stat(path, &st) != 0)
      continue;
    if (S_ISDIR(st.st_mode)) {
      cs = component_size(de->d_name);
      if (cs < 0)
        continue;
      rl = strlen(rel);
      if (rl + 1 + nl + 1 > sizeof relpath)
        continue;
      memcpy(relpath, rel, rl);
      relpath[rl] = '/';
      memcpy(relpath + rl + 1, de->d_name, nl + 1);
      theme_walk(tf, path, relpath, depth + 1, budget);
      continue;
    }
    ext = icon_file_match(de->d_name, tf->name);
    if (ext >= 0)
      note_icon(tf, path, rel, ext);
  }
  closedir(d);
}

/* look for tf->name in one theme below one icon root */
static void theme_lookup_root(ThemeFind *tf, const char *root,
                              const char *theme) {
  char tdir[DESKICON_TMP], path[DESKICON_TMP], line[DESKICON_LINE];
  FILE *f;
  int indexed = 0;

  if (!path_join(tdir, sizeof tdir, root, theme) ||
      !path_join(path, sizeof path, tdir, "index.theme"))
    return;
  f = fopen(path, "r");
  if (f) {
    while (fgets(line, sizeof line, f)) {
      char *save = NULL, *p;

      rtrim(line);
      if (strncmp(line, "Directories=", 12) != 0)
        continue;
      p = strtok_r(line + 12, ",", &save);
      while (p) {
        char *rel = ltrim(p);
        char dir[DESKICON_TMP];

        rtrim(rel);
        p = strtok_r(NULL, ",", &save);
        if (!*rel || strstr(rel, "symbolic") || strstr(rel, "@"))
          continue;
        if (path_join(dir, sizeof dir, tdir, rel)) {
          scan_theme_dir(tf, dir, rel);
          indexed = 1;
        }
      }
      break;
    }
    fclose(f);
  }
  if (!indexed) {
    int budget = 20000;

    theme_walk(tf, tdir, "", 0, &budget);
  }
}

static void theme_add(char themes[][256], int *n, const char *name) {
  int i;

  if (!name || !*name)
    return;
  for (i = 0; i < *n; i++)
    if (strcasecmp(themes[i], name) == 0)
      return;
  if (*n >= DESKICON_MAXTHEMES)
    return;
  if (copy_value(themes[*n], 256, name))
    (*n)++;
}

/* read Inherits= from <root>/<theme>/index.theme */
static void theme_inherits(const char *const *roots, int nroots,
                           const char *theme, char themes[][256], int *n) {
  int r;

  for (r = 0; r < nroots; r++) {
    char tdir[DESKICON_TMP], path[DESKICON_TMP], line[DESKICON_LINE];
    FILE *f;

    if (!path_join(tdir, sizeof tdir, roots[r], theme) ||
        !path_join(path, sizeof path, tdir, "index.theme"))
      continue;
    f = fopen(path, "r");
    if (!f)
      continue;
    while (fgets(line, sizeof line, f)) {
      char *eq, *save = NULL, *p;

      rtrim(line);
      if (line[0] == '\0' || line[0] == '#')
        continue;
      eq = strchr(line, '=');
      if (!eq)
        continue;
      *eq = '\0';
      if (strcmp(ltrim(line), "Inherits") != 0)
        continue;
      p = strtok_r(ltrim(eq + 1), ",", &save);
      while (p) {
        char *tok = ltrim(p);

        rtrim(tok);
        theme_add(themes, n, tok);
        p = strtok_r(NULL, ",", &save);
      }
      break;
    }
    fclose(f);
  }
}

static int name_ext(const char *name) {
  const char *dot = strrchr(name, '.');

  return dot ? ext_rank(dot) : -1;
}

/* plain <data>/pixmaps next to an <data>/icons root */
static int pixmap_find(const char *root, const char *name, char *path,
                       size_t pathlen) {
  int want = name_ext(name), e;
  const char *base = strrchr(root, '/');
  char pdir[DESKICON_TMP];

  if (base && strcmp(base + 1, "icons") == 0) {
    size_t n = (size_t)(base - root);

    if (n + 1 + 8 > sizeof pdir)
      return 0;
    memcpy(pdir, root, n);
    pdir[n] = '/';
    memcpy(pdir + n + 1, "pixmaps", 8);
  } else if (!path_join(pdir, sizeof pdir, root, "../pixmaps")) {
    return 0;
  }

  for (e = 0; e < 3; e++) {
    char cand[DESKICON_TMP];
    size_t n, el;

    if (want >= 0 && want != e)
      continue;
    if (!path_join(cand, sizeof cand, pdir, name))
      continue;
    if (want < 0) {
      n = strlen(cand);
      el = strlen(icon_exts[e]);
      if (n + el + 1 > sizeof cand)
        continue;
      memcpy(cand + n, icon_exts[e], el + 1);
    }
    if (access(cand, R_OK) == 0 && copy_path(cand, path, pathlen))
      return 1;
  }
  return 0;
}

static int theme_find(const DeskiconSource *src, const char *name, char *path,
                      size_t pathlen) {
  char themes[DESKICON_MAXTHEMES][256];
  ThemeFind tf;
  int nt = 0, i, r;

  theme_add(themes, &nt, src->theme);
  for (i = 0; i < nt && i < DESKICON_MAXTHEMES; i++)
    theme_inherits(src->icons, src->nicons, themes[i], themes, &nt);
  theme_add(themes, &nt, "hicolor");

  tf.name = name;
  tf.target = src->size;
  /* icon theme semantics: the first theme in the inheritance chain that has
     the icon wins; only the size is ranked inside that theme */
  for (i = 0; i < nt; i++) {
    tf.best = LONG_MAX;
    tf.path[0] = '\0';
    for (r = 0; r < src->nicons; r++)
      theme_lookup_root(&tf, src->icons[r], themes[i]);
    if (tf.path[0] && copy_path(tf.path, path, pathlen))
      return 1;
  }

  for (r = 0; r < src->nicons; r++)
    if (pixmap_find(src->icons[r], name, path, pathlen))
      return 1;
  return 0;
}

static int resolve_icon(const DeskiconSource *src, const char *icon,
                        char *path, size_t pathlen) {
  if (!icon || !*icon)
    return 0;
  if (icon[0] == '/')
    return access(icon, R_OK) == 0 && copy_path(icon, path, pathlen);
  if (!src->theme || src->size <= 0)
    return 0;
  return theme_find(src, icon, path, pathlen);
}

/* one pass over the application dirs; want_wmclass selects the pass */
static int scan(const DeskiconSource *src, const char *class,
                const char *instance, int want_wmclass, char *path,
                size_t pathlen) {
  int i;

  for (i = 0; i < src->napps; i++) {
    DIR *d = opendir(src->apps[i]);
    struct dirent *de;

    if (!d)
      continue;
    while ((de = readdir(d)) != NULL) {
      char file[DESKICON_TMP];
      Entry e;

      if (de->d_name[0] == '.' || !is_desktop_name(de->d_name))
        continue;
      if (!path_join(file, sizeof file, src->apps[i], de->d_name))
        continue;
      parse_entry(file, &e);
      if (!e.have_icon)
        continue;
      if (want_wmclass ? wmclass_matches(&e, class, instance)
                       : id_matches(file, class, instance)) {
        if (resolve_icon(src, e.icon, path, pathlen)) {
          closedir(d);
          return 1;
        }
      }
    }
    closedir(d);
  }
  return 0;
}

int deskicon_find(const DeskiconSource *src, const char *class,
                  const char *instance, char *path, size_t pathlen) {
  if (path && pathlen)
    path[0] = '\0';
  if (!src || !src->napps || !class || !*class)
    return 0;
  if (scan(src, class, instance, 1, path, pathlen))
    return 1;
  return scan(src, class, instance, 0, path, pathlen);
}

static void add_sub(char list[][DESKICON_PATH], int *n, const char *base,
                    const char *sub) {
  if (!base || !*base || *n >= DESKICON_MAXDIRS)
    return;
  if (path_join(list[*n], DESKICON_PATH, base, sub))
    (*n)++;
}

static int theme_from_file(const char *file, char *out, size_t len) {
  FILE *f = fopen(file, "r");
  char line[DESKICON_LINE];

  if (!f)
    return 0;
  while (fgets(line, sizeof line, f)) {
    char *eq, *key, *value;
    size_t n;

    rtrim(line);
    if (line[0] == '\0' || line[0] == '#' || line[0] == '[')
      continue;
    eq = strchr(line, '=');
    if (!eq)
      continue;
    *eq = '\0';
    key = ltrim(line);
    rtrim(key);
    if (strcmp(key, "gtk-icon-theme-name") != 0)
      continue;
    value = ltrim(eq + 1);
    rtrim(value);
    n = strlen(value);
    if (n >= 2 && ((value[0] == '"' && value[n - 1] == '"') ||
                   (value[0] == '\'' && value[n - 1] == '\''))) {
      value[n - 1] = '\0';
      value++;
    }
    if (*value && copy_value(out, len, value)) {
      fclose(f);
      return 1;
    }
  }
  fclose(f);
  return 0;
}

/* the GTK icon theme, read once; hicolor when nothing names one */
static const char *icon_theme(void) {
  static const char *rel[] = {".config/gtk-3.0/settings.ini",
                              ".config/gtk-4.0/settings.ini", ".gtkrc-2.0"};
  const char *home;
  size_t i;

  if (!theme_read) {
    char path[DESKICON_TMP];

    theme_read = 1;
    cached_theme[0] = '\0';
    home = getenv("HOME");
    if (home && *home) {
      for (i = 0; i < sizeof rel / sizeof rel[0]; i++)
        if (path_join(path, sizeof path, home, rel[i]) &&
            theme_from_file(path, cached_theme, sizeof cached_theme))
          break;
    }
  }
  return cached_theme[0] ? cached_theme : "hicolor";
}

static CacheEntry *cache_find(const char *key) {
  int i;

  for (i = 0; i < ncache; i++)
    if (strcmp(cache[i].key, key) == 0)
      return &cache[i];
  return NULL;
}

static CacheEntry *cache_put(const char *key) {
  CacheEntry *c;
  char *dup;
  int i;

  for (i = 0; i < ncache; i++)
    if (strcmp(cache[i].key, key) == 0)
      return &cache[i];
  dup = strdup(key);
  if (!dup)
    return NULL;
  if (ncache < DESKICON_MAXCACHE) {
    c = &cache[ncache++];
  } else {
    c = &cache[cache_victim];
    cache_victim = (cache_victim + 1) % DESKICON_MAXCACHE;
    free(c->key);
  }
  c->key = dup;
  c->found = 0;
  c->path[0] = '\0';
  return c;
}

int deskicon_lookup(const char *class, const char *instance, int size,
                    const char *theme, char *path, size_t pathlen) {
  char appdirs[DESKICON_MAXDIRS][DESKICON_PATH];
  char iconroots[DESKICON_MAXDIRS][DESKICON_PATH];
  const char *appptrs[DESKICON_MAXDIRS], *iconptrs[DESKICON_MAXDIRS];
  char datadirs[2048];
  const char *home, *data;
  char key[1024];
  CacheEntry *c;
  DeskiconSource src;
  int napps = 0, nicons = 0, i;

  if (path && pathlen)
    path[0] = '\0';
  if (!class || !*class)
    return 0;
  snprintf(key, sizeof key, "%s\x1f%s\x1f%d\x1f%s", class,
           instance ? instance : "", size, theme ? theme : "");
  c = cache_find(key);
  if (c)
    return c->found ? copy_path(c->path, path, pathlen) : 0;

  home = getenv("XDG_DATA_HOME");
  if (home && *home) {
    add_sub(appdirs, &napps, home, "applications");
    add_sub(iconroots, &nicons, home, "icons");
  } else {
    home = getenv("HOME");
    if (home && *home) {
      char share[DESKICON_TMP];

      snprintf(share, sizeof share, "%s/.local/share", home);
      add_sub(appdirs, &napps, share, "applications");
      add_sub(iconroots, &nicons, share, "icons");
      add_sub(iconroots, &nicons, home, ".icons");
    }
  }
  data = getenv("XDG_DATA_DIRS");
  if (!data || !*data)
    data = "/usr/local/share:/usr/share";
  snprintf(datadirs, sizeof datadirs, "%s", data);
  {
    char *save = NULL;
    char *p = strtok_r(datadirs, ":", &save);
    while (p) {
      if (*p) {
        add_sub(appdirs, &napps, p, "applications");
        add_sub(iconroots, &nicons, p, "icons");
      }
      p = strtok_r(NULL, ":", &save);
    }
  }
  for (i = 0; i < napps; i++)
    appptrs[i] = appdirs[i];
  for (i = 0; i < nicons; i++)
    iconptrs[i] = iconroots[i];

  src.apps = appptrs;
  src.napps = napps;
  src.icons = iconptrs;
  src.nicons = nicons;
  src.theme = (theme && *theme) ? theme : icon_theme();
  src.size = size;

  c = cache_put(key);
  if (!c)
    return 0;
  c->found = deskicon_find(&src, class, instance, c->path, sizeof c->path);
  return c->found ? copy_path(c->path, path, pathlen) : 0;
}

void deskicon_clear_cache(void) {
  int i;

  for (i = 0; i < ncache; i++)
    free(cache[i].key);
  ncache = 0;
  cache_victim = 0;
  theme_read = 0;
  cached_theme[0] = '\0';
}
