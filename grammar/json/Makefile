COLM = ../../src/colm/colm

all: json

json: json.lm parsejson.lm $(COLM)
	$(COLM) -o json parsejson.lm
