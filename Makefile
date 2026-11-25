CXX ?= g++
# A pt-api (submodulo lib/pt-api) fica intocada: o build copia os cabecalhos
# para build/pt-api e aplica os patches de patches/ (ver patches/README.md).
PTAPI_SRC := lib/pt-api/include
PTAPI_DIR := build/pt-api/include
PTAPI_PATCHES := $(wildcard patches/pt-api-*.patch)
PTAPI_STAMP := $(PTAPI_DIR)/.patched
CPPFLAGS ?= -I$(PTAPI_DIR)
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -pedantic
LDFLAGS ?=
LDLIBS ?= -pthread

TARGET := build/mainSMRDSDST
CALIBRATE := build/calibrateTmax
SOURCES := src/mainSMRDSDST.cpp src/SMRDSDST.cpp
PTAPI_HEADERS := $(wildcard $(PTAPI_SRC)/*.h)
INSTANCE := data/instances/my_example.txt
ANAND_INSTANCES := data/instances/Instances
RESULTS_DIR := results/SMRDSDST

.PHONY: all clean rebuild smoke-test gantt batch warmstart calibrate-tmax

all: $(TARGET) $(CALIBRATE)

$(PTAPI_STAMP): $(PTAPI_HEADERS) $(PTAPI_PATCHES)
	rm -rf $(PTAPI_DIR)
	mkdir -p $(PTAPI_DIR)
	cp $(PTAPI_SRC)/*.h $(PTAPI_DIR)/
	for p in $(PTAPI_PATCHES); do patch -s -d $(PTAPI_DIR) -p2 < $$p || exit 1; done
	touch $@

$(TARGET): $(SOURCES) src/SMRDSDST.h src/WarmStart.h $(PTAPI_STAMP)
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

$(CALIBRATE): src/calibrateTmax.cpp src/SMRDSDST.cpp src/SMRDSDST.h src/WarmStart.h $(PTAPI_STAMP)
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) src/calibrateTmax.cpp src/SMRDSDST.cpp $(LDFLAGS) $(LDLIBS) -o $@

smoke-test: $(TARGET)
	$(TARGET) $(INSTANCE) beam 2 4 0.01

gantt: $(TARGET)
	@mkdir -p $(RESULTS_DIR)/gantt
	$(TARGET) $(INSTANCE) gantt beam 2 4 0.01 > $(RESULTS_DIR)/gantt/example.json
	@echo "Gantt JSON written to $(RESULTS_DIR)/gantt/example.json"

batch: $(TARGET)
	bash scripts/run_anand_batch.sh $(TARGET) beam $(ANAND_INSTANCES) $(RESULTS_DIR) 2 8 0.01

warmstart: $(TARGET)
	bash scripts/run_warmstart_batch.sh $(TARGET) $(ANAND_INSTANCES) $(RESULTS_DIR)/WarmStart 0.9 10000

calibrate-tmax: $(CALIBRATE)
	@mkdir -p $(RESULTS_DIR)/WarmStart
	$(CALIBRATE) $(ANAND_INSTANCES) 1000 0.9 10000 42 $(RESULTS_DIR)/WarmStart/tmax_fixed.csv | tee $(RESULTS_DIR)/WarmStart/tmax_fixed_summary.txt

clean:
	rm -rf build

rebuild: clean all
