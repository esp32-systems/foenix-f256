# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Tests the 65C816 core on the PC with the SingleStepTests project's tests of each
#                   opcode, which are downloaded. Klaus Dormann's are in f256test.py.
#       Date :      31st December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

BUILD = ../../../../build/tests/opcodes

all: $(BUILD)/65816
	python3 -I ../../cpu65c02/test/opcodes.py 65816 $(BUILD)/data-65816 $(BUILD)/65816

$(BUILD)/65816: opcodes.c ../src/c816_state.c ../include/c816_execute.h ../include/cpu65816.h
	mkdir -p $(BUILD)
	gcc -O2 -Wall -I../include -o $@ opcodes.c ../src/c816_state.c

clean:
	rm -rf $(BUILD)

.PHONY: all clean
