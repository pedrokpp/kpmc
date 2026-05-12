CXX ?= g++

TARGET := build/kpmc.dll
IMGUI_DIR := external/imgui
APP_SRCS := $(wildcard src/*.cpp)
IMGUI_SRCS := \
	$(IMGUI_DIR)/imgui.cpp \
	$(IMGUI_DIR)/imgui_draw.cpp \
	$(IMGUI_DIR)/imgui_tables.cpp \
	$(IMGUI_DIR)/imgui_widgets.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_opengl3.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_win32.cpp
SRCS := $(APP_SRCS) $(IMGUI_SRCS)
OBJS := $(patsubst %.cpp,build/%.o,$(SRCS))

JAVA_HOME ?= C:/Program Files/Zulu/zulu-21
JNI_INCLUDE :=
JNI_INCLUDE_WIN32 :=

ifneq ($(strip $(JAVA_HOME)),)
JNI_INCLUDE := -I"$(JAVA_HOME)/include"
JNI_INCLUDE_WIN32 := -I"$(JAVA_HOME)/include/win32"
endif

CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -Isrc -I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends $(JNI_INCLUDE) $(JNI_INCLUDE_WIN32) -DWIN32_LEAN_AND_MEAN
LDFLAGS += -shared
LDLIBS += -luser32 -lgdi32 -lopengl32 -ldwmapi

.PHONY: all clean dirs

all: $(TARGET)

dirs:
	@if not exist build mkdir build

$(TARGET): $(OBJS) | dirs
	$(CXX) $(OBJS) $(LDFLAGS) $(LDLIBS) -o $(TARGET)

build/%.o: %.cpp | dirs
	@if not exist "$(subst /,\,$(@D))" mkdir "$(subst /,\,$(@D))"
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build/src/gui.o: src/embedded_font.h

clean:
	@if exist build rmdir /s /q build
