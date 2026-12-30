SUBDIRS = rust pcre dns c++ python go make bash yaml

all: rust pcre dns
	for d in $(SUBDIRS); do ( cd $$d && $(MAKE) ); done
