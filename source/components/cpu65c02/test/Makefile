# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the 65C02 core on the PC with the SingleStepTests project's tests of each
#                   opcode, which are downloaded. Klaus Dormann's are in f256test.py.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

BUILD = ../../../../build/tests/opcodes

all: $(BUILD)/65c02
	python3 -I ../../cpu65c02/test/opcodes.py 65c02 $(BUILD)/data-65c02 $(BUILD)/65c02

$(BUILD)/65c02: opcodes.c ../src/c02_state.c ../include/c02_execute.h ../include/cpu65c02.h
	mkdir -p $(BUILD)
	gcc -O2 -Wall -I../include -o $@ opcodes.c ../src/c02_state.c

clean:
	rm -rf $(BUILD)

.PHONY: all clean
