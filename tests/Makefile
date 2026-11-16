# Host tests (no board needed): make -C tests
CXX      ?= g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Werror -O1 -I../src

all: run

build/rest_logic_test: rest_logic_test.cpp ../src/hw/integrated/rest_logic.h
	mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@

build/rest_logic_test_sleeptest: rest_logic_test.cpp ../src/hw/integrated/rest_logic.h
	mkdir -p build
	$(CXX) $(CXXFLAGS) -DSLEEP_TEST=1 $< -o $@

run: build/rest_logic_test build/rest_logic_test_sleeptest
	./build/rest_logic_test
	./build/rest_logic_test_sleeptest

clean:
	rm -rf build

.PHONY: all run clean
