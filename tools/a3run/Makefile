# BMApple3 core test runner (PC):  make -C tools/a3run
ROOT := ../..
GS := $(ROOT)/third_party/gssquared/src
A3 := $(ROOT)/src/apple3
CXX ?= c++
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++20 -I $(A3) -I $(A3)/shim -I $(GS) -I $(ROOT)/third_party/z80 -Wall -Wno-unused-function
SRCS := $(A3)/apple3.cpp $(A3)/a3_cpu.cpp $(A3)/via6522.cpp $(A3)/a3disk.cpp $(A3)/a3card.cpp $(A3)/ay8910.cpp $(A3)/m68705.cpp $(A3)/upd7220.cpp $(A3)/a3acia.cpp \
        $(GS)/util/woz.cpp $(GS)/util/woz_nibblizer.cpp $(GS)/util/woz_nibblizer_525.cpp \
        a3run.cpp
OUT := build
OBJS := $(patsubst %.cpp,$(OUT)/%.o,$(notdir $(SRCS)))
vpath %.cpp $(A3) $(GS)/util .
$(OUT)/a3run: $(OBJS) $(OUT)/z80.o
	$(CXX) -o $@ $^
# unit tests of the chips (units.cpp includes apple3.cpp)
UNIT_OBJS := $(filter-out $(OUT)/apple3.o $(OUT)/a3run.o,$(OBJS)) $(OUT)/units.o $(OUT)/z80.o
$(OUT)/units: $(UNIT_OBJS)
	$(CXX) -o $@ $^
$(OUT)/units.o: units.cpp $(A3)/apple3.cpp $(wildcard $(A3)/*.h) $(A3)/shim/cpu.hpp $(A3)/shim/NClock.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) -c -o $@ $<
$(OUT)/z80.o: $(ROOT)/third_party/z80/z80.c
	@mkdir -p $(OUT)
	$(CC) -O2 -w -c -o $@ $<
$(OUT)/%.o: %.cpp $(wildcard $(A3)/*.h) $(A3)/shim/cpu.hpp $(A3)/shim/NClock.hpp
	@mkdir -p $(OUT)
	$(CXX) $(CXXFLAGS) -c -o $@ $<
clean:
	rm -rf $(OUT)
