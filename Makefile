# Pacal WM Makefile
# Targets: all, check-deps, install, uninstall, clean

PREFIX ?= /usr
BINDIR ?= $(PREFIX)/bin
DATADIR ?= $(PREFIX)/share
XSESSIONSDIR ?= $(DATADIR)/xsessions
BGDIR ?= $(DATADIR)/backgrounds/pacalwmbg
LANGDIR ?= $(DATADIR)/pacalwm/translations

FPC ?= fpc
FPCFLAGS ?= -O2

all: pacalwm

check-deps:
	@echo "Checking build dependencies..."
	@which $(FPC) >/dev/null 2>&1 || (echo "Error: Free Pascal Compiler ($(FPC)) not found. Install 'fpc'." && exit 1)
	@ldconfig -p 2>/dev/null | grep -q libX11 || [ -f /usr/lib/libX11.so ] || [ -f /usr/lib64/libX11.so ] || \
		(echo "Warning: libX11.so not found in standard paths. Ensure X11 development libraries are installed.")
	@which alacritty >/dev/null 2>&1 || echo "Notice: 'alacritty' not found. Pacal WM will fall back to 'uxterm' / 'xterm'."
	@echo "Dependencies OK."

pacalwm: pacalwm.pas
	$(FPC) $(FPCFLAGS) pacalwm.pas

install: all
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 pacalwm $(DESTDIR)$(BINDIR)/pacalwm
	install -m 755 pacalcfg $(DESTDIR)$(BINDIR)/pacalcfg
	install -m 755 pacalshot $(DESTDIR)$(BINDIR)/pacalshot
	install -m 755 pacalabout $(DESTDIR)$(BINDIR)/pacalabout
	install -m 755 session/pacalwm-session $(DESTDIR)$(BINDIR)/pacalwm-session
	install -d $(DESTDIR)$(XSESSIONSDIR)
	install -m 644 xsessions/pacalwm.desktop $(DESTDIR)$(XSESSIONSDIR)/pacalwm.desktop
	install -d $(DESTDIR)$(BGDIR)
	install -m 644 backgrounds/*.jpg $(DESTDIR)$(BGDIR)/
	install -d $(DESTDIR)$(LANGDIR)
	install -m 644 translations/*.lang $(DESTDIR)$(LANGDIR)/

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/pacalwm
	rm -f $(DESTDIR)$(BINDIR)/pacalcfg
	rm -f $(DESTDIR)$(BINDIR)/pacalshot
	rm -f $(DESTDIR)$(BINDIR)/pacalabout
	rm -f $(DESTDIR)$(BINDIR)/pacalwm-session
	rm -f $(DESTDIR)$(XSESSIONSDIR)/pacalwm.desktop
	rm -rf $(DESTDIR)$(BGDIR)
	rm -rf $(DESTDIR)$(LANGDIR)

clean:
	rm -f pacalwm *.o

.PHONY: all check-deps install uninstall clean
