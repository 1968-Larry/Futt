# Host unit tests for the hardware-independent firmware modules.
#   make          build and run with the default standard (gnu++11, like
#                 older ESP32 Arduino cores)
#   make STD=gnu++2b   build and run with a recent standard

STD ?= gnu++11
CXX ?= g++
SRC_DIR := ../firmware/FUTT/src
BUILD := build/$(STD)

CXXFLAGS := -std=$(STD) -Wall -Wextra -Werror -Wshadow -O1 -g -I$(SRC_DIR) -I.

FIRMWARE_SRCS := text_format.cpp crc32.cpp protocol.cpp seq_tracker.cpp race_data.cpp \
                 identity.cpp para_engine.cpp speed_engine.cpp settings.cpp settings_table.cpp \
                 civil_time.cpp unit_role.cpp sha256.cpp
TEST_SRCS := test_main.cpp test_hooks_stub.cpp test_basics.cpp test_race.cpp \
             test_engines.cpp test_settings.cpp

OBJS := $(addprefix $(BUILD)/fw_,$(FIRMWARE_SRCS:.cpp=.o)) \
        $(addprefix $(BUILD)/,$(TEST_SRCS:.cpp=.o))

.PHONY: run clean
run: $(BUILD)/tests $(BUILD)/display_tests
	./$(BUILD)/tests
	./$(BUILD)/display_tests

# Display firmware logic; it uses the Arduino String, taken from the host
# stand-ins in tools/hostsim/stubs.
DISP_DIR := ../firmware/FUTTDisplay/src
DISP_FLAGS := -std=$(STD) -Wall -Wextra -Werror -Wshadow -O1 -g -I../tools/hostsim/stubs \
              -I$(DISP_DIR) -I.
DISP_OBJS := $(BUILD)/disp_evt_parse.o $(BUILD)/disp_split_pairer.o $(BUILD)/test_display.o \
             $(BUILD)/test_main.o

$(BUILD)/display_tests: $(DISP_OBJS)
	$(CXX) $(DISP_FLAGS) -o $@ $^

$(BUILD)/disp_%.o: $(DISP_DIR)/%.cpp | $(BUILD)
	$(CXX) $(DISP_FLAGS) -c $< -o $@

$(BUILD)/test_display.o: test_display.cpp | $(BUILD)
	$(CXX) $(DISP_FLAGS) -c $< -o $@

$(BUILD)/tests: $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD)/fw_%.o: $(SRC_DIR)/%.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cpp | $(BUILD)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build
