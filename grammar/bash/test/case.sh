# Case commands.
case a in b) c;; esac
case $a in
	b | c) d ;;
	(e) f; g ;;
	"h i" | $j | k*[!l]) ;;
	*)
		m
		n
esac
case a in esac
case a in b) esac
case a in b) c; esac
case a in b) c
esac
case a in b) (c) esac
case a in b) c;& d) e;;& f) g;; esac
case a
in

b)

c

;;

esac
case a in if) b;; in) c;; (do) d;; esac
case a in @(b|c)) d;; ?) e;; -*|--) f;; [0-9]) g;; esac
case a in a#b) c;; # d) e;;
	f) g;; esac
case "$a$b" in *"$c"*) d;; '') e;; ~) f;; esac >g
case a in b) if c; then d; fi;; e) for f in g; do h; done; esac
case a in b) c & ;; d) e & esac
