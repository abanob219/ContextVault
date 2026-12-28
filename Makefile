CXX ?= c++
CXXFLAGS ?= -O2 -std=c++20 -Wall -Wextra -Wpedantic
CPPFLAGS += -Iinclude
BUILD := build
CORE := src/contextvault.cpp src/benchmark.cpp
.PHONY: all test clean benchmark
all: $(BUILD)/contextvault
$(BUILD):
	mkdir -p $@
$(BUILD)/contextvault: src/main.cpp $(CORE) include/contextvault.hpp | $(BUILD)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) src/main.cpp $(CORE) -o $@
test: $(BUILD)/contextvault
	python3 -m unittest discover -s tests -v
benchmark: $(BUILD)/contextvault
	$(BUILD)/contextvault benchmark
clean:
	rm -rf $(BUILD)
