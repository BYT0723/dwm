/* See LICENSE file for copyright and license details.
 *
 * Unit tests for deskicon.c: the .desktop fallback for clients that do not
 * publish _NET_WM_ICON. The lookup is free of X dependencies so it is tested
 * standalone against throwaway application and icon directories. Build and
 * run with `make test`. */
#define _XOPEN_SOURCE 700

#include "../deskicon.h"

#include <errno.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...)                                                       \
  do {                                                                         \
    checks++;                                                                  \
    if (!(cond)) {                                                             \
      failures++;                                                              \
      printf("FAIL %s:%d: ", __FILE__, __LINE__);                              \
      printf(__VA_ARGS__);                                                     \
      printf("\n");                                                            \
    }                                                                          \
  } while (0)

/* join two path pieces into dst; returns dst */
static char *join(char *dst, size_t len, const char *a, const char *b) {
  snprintf(dst, len, "%s/%s", a, b);
  return dst;
}

static int mkdirp(const char *path) {
  char buf[2048];
  char *p;

  if (strlen(path) >= sizeof buf)
    return 0;
  strcpy(buf, path);
  for (p = buf + 1; *p; p++) {
    if (*p == '/') {
      *p = '\0';
      if (mkdir(buf, 0700) != 0 && errno != EEXIST)
        return 0;
      *p = '/';
    }
  }
  return mkdir(buf, 0700) == 0 || errno == EEXIST;
}

static int remove_entry(const char *path, const struct stat *sb, int flag,
                        struct FTW *ftw) {
  (void)sb;
  (void)flag;
  (void)ftw;
  return remove(path);
}

/* remove the throwaway fixture tree; nftw visits children before parents */
static void rmtree(const char *path) {
  nftw(path, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
}

static int writefile(const char *path, const char *content) {
  FILE *f = fopen(path, "w");

  if (!f)
    return 0;
  fputs(content, f);
  return fclose(f) == 0;
}

/* create base/rel with its parent dirs; out receives the full path */
static void fixture_file(const char *base, const char *rel, char *out,
                         size_t outlen, const char *content) {
  char path[2048], dir[2048];
  char *slash;
  size_t n;

  snprintf(path, sizeof path, "%s/%s", base, rel);
  n = strlen(path);
  if (n >= sizeof dir)
    return;
  memcpy(dir, path, n + 1);
  slash = strrchr(dir, '/');
  if (slash) {
    *slash = '\0';
    mkdirp(dir);
  }
  writefile(path, content);
  if (out && outlen)
    snprintf(out, outlen, "%s", path);
}

/* run one find() case; want NULL means "no icon" */
static void find_case(const char *name, const DeskiconSource *src,
                      const char *class, const char *instance,
                      const char *want) {
  char path[2048] = "";
  int n = deskicon_find(src, class, instance, path, sizeof path);

  if (want) {
    CHECK(n == 1, "%s: found %d, want 1", name, n);
    CHECK(strcmp(path, want) == 0, "%s: path '%s', want '%s'", name, path,
          want);
  } else {
    CHECK(n == 0, "%s: found %d, want 0 (path '%s')", name, n, path);
  }
}

int main(void) {
  char base[1024];
  char *tmp = getenv("TMPDIR");
  char dir[2048], icon[2048], icon2[2048], file[2048], buf[4096];
  const char *one[1];
  const char *two[2];

  if (!tmp || !*tmp)
    tmp = "/tmp/opencode";
  snprintf(base, sizeof base, "%s/deskicon-test.XXXXXX", tmp);
  if (!mkdtemp(base)) {
    perror("mkdtemp");
    return 1;
  }

  /* a readable icon file the absolute-path entries can point at */
  fixture_file(base, "icon-a.png", icon, sizeof icon, "x");
  fixture_file(base, "icon-b.png", icon2, sizeof icon2, "x");

  { /* a desktop id matching WM_CLASS, absolute Icon */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/basename", base);
    CHECK(mkdirp(dir), "mkdir basename");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\nName=wechat\nType=Application\nIcon=%s\n",
             icon);
    CHECK(writefile(file, buf), "write wechat.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("basename", &src, "wechat", "wechat", icon);
  }

  { /* StartupWMClass wins even when the file id does not match */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/wmclass", base);
    CHECK(mkdirp(dir), "mkdir wmclass");
    join(file, sizeof file, dir, "com.tencent.WeChat.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\nStartupWMClass=wechat\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write wmclass.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("wmclass", &src, "wechat", "wechat", icon);
  }

  { /* matching is case-insensitive on both sides */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/case", base);
    CHECK(mkdirp(dir), "mkdir case");
    join(file, sizeof file, dir, "qq.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write qq.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("case", &src, "QQ", "qq", icon);
  }

  { /* the instance name matches StartupWMClass too */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/instance", base);
    CHECK(mkdirp(dir), "mkdir instance");
    join(file, sizeof file, dir, "some-helper.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\nStartupWMClass=WeChatAppEx\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write helper.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("instance", &src, "other", "WeChatAppEx", icon);
  }

  { /* a named icon without a theme source is not resolved */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/nameicon", base);
    CHECK(mkdirp(dir), "mkdir nameicon");
    join(file, sizeof file, dir, "wechat.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nName=wechat\nIcon=wechat\n"),
          "write nameicon.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("name-icon-no-theme", &src, "wechat", "wechat", NULL);
  }

  { /* no matching entry at all */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/nomatch", base);
    CHECK(mkdirp(dir), "mkdir nomatch");
    join(file, sizeof file, dir, "firefox.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write firefox.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("no-match", &src, "wechat", "wechat", NULL);
  }

  { /* an Icon outside [Desktop Entry] (e.g. a desktop action) is ignored */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/group", base);
    CHECK(mkdirp(dir), "mkdir group");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\nName=wechat\n\n[Desktop Action new]\nIcon=%s\n",
             icon);
    CHECK(writefile(file, buf), "write group.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("wrong-group", &src, "wechat", "wechat", NULL);
  }

  { /* CRLF line endings */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/crlf", base);
    CHECK(mkdirp(dir), "mkdir crlf");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\r\nName=wechat\r\nIcon=%s\r\n", icon);
    CHECK(writefile(file, buf), "write crlf.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("crlf", &src, "wechat", "wechat", icon);
  }

  { /* local application dirs shadow system ones for the same id */
    DeskiconSource src = {0};
    char local[2048], sys[2048], licon[2048];
    snprintf(local, sizeof local, "%s/local", base);
    snprintf(sys, sizeof sys, "%s/system", base);
    CHECK(mkdirp(local), "mkdir local");
    CHECK(mkdirp(sys), "mkdir system");
    fixture_file(base, "icon-local.png", licon, sizeof licon, "x");
    join(file, sizeof file, local, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", licon);
    CHECK(writefile(file, buf), "write local wechat.desktop");
    join(file, sizeof file, sys, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon2);
    CHECK(writefile(file, buf), "write system wechat.desktop");
    two[0] = local;
    two[1] = sys;
    src.apps = two;
    src.napps = 2;
    find_case("local-first", &src, "wechat", "wechat", licon);
  }

  { /* StartupWMClass match outranks an id match in another file */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/precedence", base);
    CHECK(mkdirp(dir), "mkdir precedence");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write id-match.desktop");
    join(file, sizeof file, dir, "other.desktop");
    snprintf(buf, sizeof buf,
             "[Desktop Entry]\nStartupWMClass=wechat\nIcon=%s\n", icon2);
    CHECK(writefile(file, buf), "write wmclass-match.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("wmclass-precedence", &src, "wechat", "wechat", icon2);
  }

  { /* localized Icon keys do not stand in for the plain one */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/localized", base);
    CHECK(mkdirp(dir), "mkdir localized");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon[zh_CN]=%s\n", icon);
    CHECK(writefile(file, buf), "write localized.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("localized-icon", &src, "wechat", "wechat", NULL);
  }

  { /* an absolute path that does not exist is not used */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/missingfile", base);
    CHECK(mkdirp(dir), "mkdir missingfile");
    join(file, sizeof file, dir, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s/nope.png\n", base);
    CHECK(writefile(file, buf), "write missingfile.desktop");
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("missing-icon-file", &src, "wechat", "wechat", NULL);
  }

  { /* malformed lines and a line longer than the reader are skipped */
    DeskiconSource src = {0};
    snprintf(dir, sizeof dir, "%s/malformed", base);
    CHECK(mkdirp(dir), "mkdir malformed");
    join(file, sizeof file, dir, "wechat.desktop");
    memset(buf, 'x', sizeof buf - 1);
    buf[sizeof buf - 1] = '\0';
    {
      FILE *f = fopen(file, "w");
      CHECK(f != NULL, "open malformed.desktop");
      if (f) {
        fputs("garbage\n[Desktop Entry]\nIcon\nIcon=\n=foo\n", f);
        fputs(buf, f);
        fputs("\n", f);
        fprintf(f, "StartupWMClass=wechat\nIcon=%s\n", icon);
        fclose(f);
      }
    }
    one[0] = dir;
    src.apps = one;
    src.napps = 1;
    find_case("malformed", &src, "wechat", "wechat", icon);
  }

  /* named-icon cases share one icon root tree */
  {
    char iconsdir[4096], appsdir[4096], named[2048];
    char hero[2048], white[2048], p16[2048], p48[2048], psvg[2048];
    char inh[2048], hic[2048], pix[2048], extpng[2048], extsvg[2048];
    char big[2048];
    const char *ilist[1];
    DeskiconSource src = {0};

    snprintf(named, sizeof named, "%s/named", base);
    snprintf(iconsdir, sizeof iconsdir, "%s/icons", named);
    snprintf(appsdir, sizeof appsdir, "%s/apps", named);
    CHECK(mkdirp(iconsdir), "mkdir named/icons");
    CHECK(mkdirp(appsdir), "mkdir named/apps");

    fixture_file(named, "icons/MyTheme/48x48/apps/foo.png", hero,
                 sizeof hero, "x");
    fixture_file(named, "icons/MyTheme/apps/22/bar.png", white, sizeof white,
                 "x");
    fixture_file(named, "icons/MyTheme/16x16/apps/baz.png", p16, sizeof p16,
                 "x");
    fixture_file(named, "icons/MyTheme/48x48/apps/baz.png", p48, sizeof p48,
                 "x");
    fixture_file(named, "icons/MyTheme/scalable/apps/qux.svg", psvg,
                 sizeof psvg, "x");
    fixture_file(named, "icons/Child/index.theme", NULL, 0,
                 "[Icon Theme]\nName=Child\nInherits=Parent\n");
    fixture_file(named, "icons/Parent/22x22/apps/inh.png", inh, sizeof inh,
                 "x");
    fixture_file(named, "icons/hicolor/32x32/apps/hi.png", hic, sizeof hic,
                 "x");
    fixture_file(named, "icons/SymTheme/apps/symbolic/sym.png", NULL, 0, "x");
    fixture_file(named, "pixmaps/pix.png", pix, sizeof pix, "x");
    fixture_file(named, "icons/ExtTheme/22x22/apps/ext.png", extpng,
                 sizeof extpng, "x");
    fixture_file(named, "icons/ExtTheme/22x22/apps/ext.svg", extsvg,
                 sizeof extsvg, "x");
    fixture_file(named, "icons/MyTheme/99999999999999999999@2x/apps/big.png",
                 big, sizeof big, "x");

    join(file, sizeof file, appsdir, "fooapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=foo\n"), "write fooapp");
    join(file, sizeof file, appsdir, "barapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=bar\n"), "write barapp");
    join(file, sizeof file, appsdir, "sizeapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=baz\n"), "write sizeapp");
    join(file, sizeof file, appsdir, "quxapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=qux\n"), "write quxapp");
    join(file, sizeof file, appsdir, "inhapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=inh\n"), "write inhapp");
    join(file, sizeof file, appsdir, "hiapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=hi\n"), "write hiapp");
    join(file, sizeof file, appsdir, "symapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=sym\n"), "write symapp");
    join(file, sizeof file, appsdir, "pixapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=pix\n"), "write pixapp");
    join(file, sizeof file, appsdir, "extapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=ext.svg\n"), "write extapp");
    join(file, sizeof file, appsdir, "bigapp.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=big\n"), "write bigapp");

    ilist[0] = iconsdir;
    src.apps = one;
    src.napps = 1;
    src.icons = ilist;
    src.nicons = 1;

    one[0] = appsdir;
    src.theme = "MyTheme";
    src.size = 22;
    find_case("named-basic", &src, "fooapp", "fooapp", hero);
    find_case("named-nonstandard-layout", &src, "barapp", "barapp", white);
    find_case("named-prefer-up", &src, "sizeapp", "sizeapp", p48);
    src.size = 64;
    find_case("named-prefer-largest-below", &src, "sizeapp", "sizeapp", p48);
    find_case("named-scalable", &src, "quxapp", "quxapp", psvg);
    src.size = 22;
    src.theme = "Child";
    find_case("named-inherits", &src, "inhapp", "inhapp", inh);
    src.theme = "MissingTheme";
    find_case("named-hicolor", &src, "hiapp", "hiapp", hic);
    find_case("named-symbolic-skipped", &src, "symapp", "symapp", NULL);
    find_case("named-pixmaps", &src, "pixapp", "pixapp", pix);
    src.theme = "ExtTheme";
    find_case("named-extension", &src, "extapp", "extapp", extsvg);
    src.theme = "MyTheme";
    find_case("named-huge-size-dir", &src, "bigapp", "bigapp", NULL);
    src.theme = NULL;
    find_case("named-null-theme", &src, "fooapp", "fooapp", NULL);
  }

  { /* lookup() caches hits and misses until the cache is cleared */
    char home[2048], apps[2048], empty[2048], oldhome[2048], olddirs[2048];
    char path[2048] = "";
    const char *oldh = getenv("XDG_DATA_HOME");
    const char *oldd = getenv("XDG_DATA_DIRS");

    snprintf(home, sizeof home, "%s/cachehome", base);
    join(apps, sizeof apps, home, "applications");
    CHECK(mkdirp(apps), "mkdir cachehome/applications");
    snprintf(empty, sizeof empty, "%s/cacheempty", base);
    CHECK(mkdirp(empty), "mkdir cacheempty");
    join(file, sizeof file, apps, "wechat.desktop");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "write cached wechat.desktop");

    snprintf(oldhome, sizeof oldhome, "%s", oldh ? oldh : "");
    snprintf(olddirs, sizeof olddirs, "%s", oldd ? oldd : "");
    setenv("XDG_DATA_HOME", home, 1);
    setenv("XDG_DATA_DIRS", empty, 1);
    deskicon_clear_cache();

    CHECK(deskicon_lookup("wechat", "wechat", 0, NULL, path, sizeof path) == 1 &&
              strcmp(path, icon) == 0,
          "cache: first lookup finds %s", icon);
    CHECK(unlink(file) == 0, "cache: remove desktop file");
    CHECK(deskicon_lookup("wechat", "wechat", 0, NULL, path, sizeof path) == 1,
          "cache: hit survives the file disappearing");
    deskicon_clear_cache();
    CHECK(deskicon_lookup("wechat", "wechat", 0, NULL, path, sizeof path) == 0,
          "cache: cleared hit is re-resolved to a miss");
    snprintf(buf, sizeof buf, "[Desktop Entry]\nIcon=%s\n", icon);
    CHECK(writefile(file, buf), "cache: recreate desktop file");
    CHECK(deskicon_lookup("wechat", "wechat", 0, NULL, path, sizeof path) == 0,
          "cache: miss survives the file appearing");
    deskicon_clear_cache();
    CHECK(deskicon_lookup("wechat", "wechat", 0, NULL, path, sizeof path) == 1,
          "cache: cleared miss is re-resolved to a hit");

    if (oldh)
      setenv("XDG_DATA_HOME", oldhome, 1);
    else
      unsetenv("XDG_DATA_HOME");
    if (oldd)
      setenv("XDG_DATA_DIRS", olddirs, 1);
    else
      unsetenv("XDG_DATA_DIRS");
    deskicon_clear_cache();
  }

  { /* lookup() reads the theme from the GTK settings and caches per size */
    char home[2048], apps[2048], settings[4096], p16[2048], p32[2048], p48[2048];
    char path[2048] = "";
    const char *oh = getenv("XDG_DATA_HOME");
    const char *od = getenv("XDG_DATA_DIRS");
    const char *ohome = getenv("HOME");
    char oldhome[2048], olddirs[2048], oldhomevar[2048];

    snprintf(home, sizeof home, "%s/settingshome", base);
    join(apps, sizeof apps, home, "applications");
    CHECK(mkdirp(apps), "mkdir settingshome/applications");
    snprintf(settings, sizeof settings, "%s/.config/gtk-3.0", home);
    CHECK(mkdirp(settings), "mkdir settingshome/.config/gtk-3.0");
    join(file, sizeof file, settings, "settings.ini");
    CHECK(writefile(file,
                    "[Settings]\ngtk-icon-theme-name = \"TestTheme\"\n"),
          "write gtk settings.ini");
    join(file, sizeof file, apps, "pick.desktop");
    CHECK(writefile(file, "[Desktop Entry]\nIcon=pick\n"),
          "write pick.desktop");
    fixture_file(home, "icons/TestTheme/16x16/apps/pick.png", p16,
                 sizeof p16, "x");
    fixture_file(home, "icons/TestTheme/48x48/apps/pick.png", p48,
                 sizeof p48, "x");
    fixture_file(home, "icons/OtherTheme/32x32/apps/pick.png", p32,
                 sizeof p32, "x");

    snprintf(oldhome, sizeof oldhome, "%s", oh ? oh : "");
    snprintf(olddirs, sizeof olddirs, "%s", od ? od : "");
    snprintf(oldhomevar, sizeof oldhomevar, "%s", ohome ? ohome : "");
    setenv("XDG_DATA_HOME", home, 1);
    setenv("XDG_DATA_DIRS", "", 1);
    setenv("HOME", home, 1);
    deskicon_clear_cache();

    CHECK(deskicon_lookup("pick", "pick", 16, NULL, path, sizeof path) == 1 &&
              strcmp(path, p16) == 0,
          "settings: size 16 picks the 16px icon");
    CHECK(deskicon_lookup("pick", "pick", 48, NULL, path, sizeof path) == 1 &&
              strcmp(path, p48) == 0,
          "settings: size 48 picks the 48px icon");
    CHECK(deskicon_lookup("pick", "pick", 16, NULL, path, sizeof path) == 1 &&
              strcmp(path, p16) == 0,
          "settings: size is part of the cache key");
    CHECK(deskicon_lookup("pick", "pick", 32, "OtherTheme", path,
                          sizeof path) == 1 &&
              strcmp(path, p32) == 0,
          "settings: explicit theme overrides the GTK settings");
    CHECK(deskicon_lookup("pick", "pick", 32, NULL, path, sizeof path) == 1 &&
              strcmp(path, p48) == 0,
          "settings: NULL theme falls back to the GTK settings");

    if (oh)
      setenv("XDG_DATA_HOME", oldhome, 1);
    else
      unsetenv("XDG_DATA_HOME");
    if (od)
      setenv("XDG_DATA_DIRS", olddirs, 1);
    else
      unsetenv("XDG_DATA_DIRS");
    if (ohome)
      setenv("HOME", oldhomevar, 1);
    else
      unsetenv("HOME");
    deskicon_clear_cache();
  }

  rmtree(base);

  printf("%s: %d checks, %d failures\n", failures ? "FAILED" : "ok", checks,
         failures);
  return failures ? 1 : 0;
}
