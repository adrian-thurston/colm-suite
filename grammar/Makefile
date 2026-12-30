SUBDIRS = rust pcre dns c++ python go make bash yaml julia ocaml zig javascript json

all: rust pcre dns
	for d in $(SUBDIRS); do ( cd $$d && $(MAKE) ); done
