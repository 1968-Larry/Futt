# Builds the complete firmware against host stand-ins for the Arduino/ESP32
# libraries and runs end-to-end scenarios (master, START, SPLIT, saved
# settings) plus the display firmware scenario.
#   make            build with gnu++2b (as the ESP32 Arduino core 3.x) and run
#   make STD=gnu++11

STD ?= gnu++2b
CXX ?= g++
FW := ../../firmware/FUTT/src
BUILD := build/$(STD)
WARN := -std=$(STD) -Wall -Wextra -Werror -Wshadow -O1 -g
CXXFLAGS := $(WARN) -Istubs -I$(FW) -I.

FW_SRCS := $(notdir $(wildcard $(FW)/*.cpp))
OBJS := $(addprefix $(BUILD)/fw_,$(FW_SRCS:.cpp=.o)) $(BUILD)/stubs.o $(BUILD)/sim_master.o \
        $(BUILD)/scenarios.o

.PHONY: run clean
run: $(BUILD)/sim $(BUILD)/tester $(BUILD)/display
	./$(BUILD)/sim master
	./$(BUILD)/sim start
	./$(BUILD)/sim split
	./$(BUILD)/sim persist
	./$(BUILD)/sim setup
	./$(BUILD)/tester
	./$(BUILD)/display

# The standalone BLE signal tester sketch, compiled against the same stubs.
$(BUILD)/tester: ../../firmware/BleSignalTester/BleSignalTester.ino tester_host.cpp $(BUILD)/stubs.o
	$(CXX) $(CXXFLAGS) -x c++ $< -x none tester_host.cpp $(BUILD)/stubs.o -o $@

# The display firmware (Matrix Portal S3) with its own scenario.
DISP := ../../firmware/FUTTDisplay
DISP_SRCS := $(notdir $(wildcard $(DISP)/src/*.cpp))
DISP_OBJS := $(addprefix $(BUILD)/disp_,$(DISP_SRCS:.cpp=.o)) $(BUILD)/disp_ino.o \
             $(BUILD)/display_scenarios.o $(BUILD)/stubs.o
DISP_FLAGS := $(WARN) -Istubs -I$(DISP)/src -I$(DISP) -I.

$(BUILD)/display: $(DISP_OBJS)
	$(CXX) $(DISP_FLAGS) -o $@ $^

$(BUILD)/disp_%.o: $(DISP)/src/%.cpp $(wildcard $(DISP)/src/*.h) $(DISP)/display_config.h | $(BUILD)
	$(CXX) $(DISP_FLAGS) -c $< -o $@

$(BUILD)/disp_ino.o: $(DISP)/FUTTDisplay.ino $(wildcard $(DISP)/src/*.h) $(DISP)/display_config.h | $(BUILD)
	$(CXX) $(DISP_FLAGS) -x c++ -c $< -o $@

$(BUILD)/display_scenarios.o: display_scenarios.cpp $(wildcard stubs/*.h) sim.h | $(BUILD)
	$(CXX) $(DISP_FLAGS) -c $< -o $@

$(BUILD)/sim: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD)/fw_%.o: $(FW)/%.cpp $(wildcard $(FW)/*.h) $(FW)/../hw_config.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cpp $(wildcard stubs/*.h) sim.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build
