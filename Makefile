# dwm - dynamic window manager
# See LICENSE file for copyright and license details.

include config.mk

SRC = anim.c barparse.c deskicon.c drw.c dwm.c util.c xsettings.c
OBJ = ${SRC:.c=.o}

all: dwm

.c.o:
	${CC} -c ${CFLAGS} -MMD -MP $<

${OBJ}: config.h config.mk status-ids.h
-include ${OBJ:.o=.d}

dwm: ${OBJ}
	${CC} -o $@ ${OBJ} ${LDFLAGS}

# status ids: status-ids.def is the single source of truth; make derives
# both the C enum header and the shell assignments from it in one step
# (the shell sources the generated .sh, so editing the def updates both
# sides with no manual sync step)
status-ids.h contrib/status-ids.sh: status-ids.def tests/gen-status-ids.sh
	./tests/gen-status-ids.sh

tests/anim_test: tests/anim_test.c anim.c anim.h
	${CC} -std=c99 -pedantic -Wall -Os -o $@ tests/anim_test.c anim.c

tests/barparse_test: tests/barparse_test.c barparse.c barparse.h status-ids.h
	${CC} -std=c99 -pedantic -Wall -Os -o $@ tests/barparse_test.c barparse.c

tests/deskicon_test: tests/deskicon_test.c deskicon.c deskicon.h
	${CC} -std=c99 -pedantic -Wall -Os -o $@ tests/deskicon_test.c deskicon.c

tests/xsettings_test: tests/xsettings_test.c xsettings.c xsettings.h
	${CC} -std=c99 -pedantic -Wall -Os -o $@ tests/xsettings_test.c xsettings.c

test: tests/anim_test tests/barparse_test tests/deskicon_test tests/xsettings_test
	./tests/anim_test
	./tests/barparse_test
	./tests/deskicon_test
	./tests/xsettings_test
	./tests/check-status-ids.sh
	./tests/check-man-keys.sh
	./tests/check-doc-drift.sh

# X regression checks: each script owns its Xvfb display (passed as $1, one
# unique display per script) and tears it down itself, so a plain serial loop
# is enough. check-x uses displays :60-:84; smoke uses :85-:99.
check-x: dwm
	@set -e; \
	i=60; \
	for t in close-window-check configure-request-check cursor-theme-check \
		demands-attention-check desktop-toggle-check floating-center \
		frame-extents-check fullscreen-titlebar-check moveresize-check \
		moveresize-window-check moveresize-minsize-check \
		moveresize-resize-dirs-check tagview-check title-toggle-check \
		window-type-float-check tags-pill-check tags-pill-anim-check \
		hover-preview-height-check pill-width-anim-check \
		status-monitor-snap-check layoutmenu-check many-clients-check \
		sizehints-max-check showhide-monitor-check systray-width-check; do \
		echo "==> tests/$$t.sh :$$i"; \
		./tests/$$t.sh ":$$i"; \
		i=$$((i + 1)); \
	done

# end-to-end bar test on a private Xvfb display; needs Xvfb, xterm, xdotool,
# xsetroot, xwininfo, xwd and ImageMagick (convert/compare)
smoke: dwm
	@set -e; \
	i=85; \
	for t in dwm-smoke icon-fallback-check tab-icon-stroke-check \
		tab-halo-anim-check tab-active-title-check \
		check-status-graphics-pill systray-monitor-check \
		systray-guards-check systray-icon-size-check \
		systray-manager-check systray-fold-check \
		bar-slot-budget-check hot-restart-check usr1-reload-check \
		ewmh-state-check; do \
		./tests/$$t.sh ":$$i"; \
		i=$$((i + 1)); \
	done

clean:
	rm -f dwm ${OBJ} ${OBJ:.o=.d} status-ids.h contrib/status-ids.sh dwm-${VERSION}.tar.gz tests/anim_test tests/barparse_test tests/deskicon_test tests/xsettings_test

# The tarball must be self-contained: vanitygaps.c is #included from config.h,
# not compiled on its own, and tests/gen-status-ids.sh regenerates status-ids.h
# at build time. The trap removes a half-copied tree on any failure.
dist: clean
	@set -e; \
	trap 'rm -rf dwm-${VERSION}' EXIT; \
	rm -rf dwm-${VERSION}; \
	mkdir -p dwm-${VERSION}/tests; \
	cp -R LICENSE Makefile README.md config.h config.mk\
		anim.h barparse.h deskicon.h xsettings.h status-ids.def dwm.1 drw.h util.h ${SRC}\
		vanitygaps.c dwm.png transient.c dwm-${VERSION}; \
	cp tests/gen-status-ids.sh dwm-${VERSION}/tests/; \
	tar -cf dwm-${VERSION}.tar dwm-${VERSION}; \
	gzip dwm-${VERSION}.tar

# Regression guard for dist: the tarball must build standalone, with nothing
# borrowed from the source tree.
distcheck: dist
	@tmp=$$(mktemp -d) || exit 1; \
	trap 'rm -rf "$$tmp"' EXIT INT TERM HUP; \
	tar -xzf dwm-${VERSION}.tar.gz -C "$$tmp" || exit 1; \
	make -C "$$tmp/dwm-${VERSION}" || { echo 'distcheck: tarball build failed' >&2; exit 1; }; \
	echo "distcheck: dwm-${VERSION}.tar.gz builds cleanly"

install: all
	mkdir -p ${DESTDIR}${PREFIX}/bin
	cp -f dwm ${DESTDIR}${PREFIX}/bin
	chmod 755 ${DESTDIR}${PREFIX}/bin/dwm
	mkdir -p ${DESTDIR}${MANPREFIX}/man1
	sed "s/VERSION/${VERSION}/g" < dwm.1 > ${DESTDIR}${MANPREFIX}/man1/dwm.1
	chmod 644 ${DESTDIR}${MANPREFIX}/man1/dwm.1

# ship the generated shell assignments to the writer's home: copy only when
# the ids changed (an unchanged install keeps mtime and is a no-op).
# Explicit opt-in: plain `make install` never writes HOME; install.sh calls
# this target itself. Override: make install-ids STATUS_IDS_DIR=/somewhere
STATUS_IDS_DIR ?=
install-ids: contrib/status-ids.sh
	@dst='$(STATUS_IDS_DIR)'; \
	if [ -z "$$dst" ]; then \
		home='$(HOME)'; \
		if [ "$$(id -u)" = 0 ] && [ -n "$${SUDO_USER:-}" ]; then \
			home=$$(getent passwd "$$SUDO_USER" | cut -d: -f6); \
			[ -n "$$home" ] || home='$(HOME)'; \
		fi; \
		dst="$$home/.dwm"; \
	fi; \
	mkdir -p "$$dst"; \
	if [ ! -L "$$dst/status-ids.sh" ] && \
		cmp -s contrib/status-ids.sh "$$dst/status-ids.sh" 2>/dev/null; then \
		echo 'install-ids: status ids unchanged'; \
	else \
		tmp=$$(mktemp "$$dst/.status-ids.sh.XXXXXX") || exit 1; \
		cp contrib/status-ids.sh "$$tmp" || { rm -f "$$tmp"; exit 1; }; \
		chmod 644 "$$tmp"; \
		rm -f "$$dst/status-ids.sh"; \
		mv -f "$$tmp" "$$dst/status-ids.sh" || { rm -f "$$tmp"; exit 1; }; \
		echo "install-ids: installed $$dst/status-ids.sh (restart the status daemon)"; \
	fi

# Remove only what make install put under DESTDIR/PREFIX. ~/.dwm belongs to
# install-ids and is never touched here.
uninstall:
	rm -f ${DESTDIR}${PREFIX}/bin/dwm\
		${DESTDIR}${MANPREFIX}/man1/dwm.1

.PHONY: all check-x clean dist distcheck install install-ids uninstall test smoke
