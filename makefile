EXENAME=NGPad
DEFINES=$(options) HAVE_W32API_H __WXMSW__ _UNICODE WXUSINGDLL NOPCH

VERSION_MAJOR:=$(shell lua -e "print(os.date('%Y')+0)")
VERSION_MINOR:=$(shell lua -e "print(os.date('%m')+0)")
VERSION_BUILD_MAJOR:=$(shell lua -e "print(os.date('%d')+0)")
VERSION_BUILD_MINOR:=$(shell lua -e "print(os.date('%H')+0)")
VERSION_STRING=$(VERSION_MAJOR).$(VERSION_MINOR).$(VERSION_BUILD_MAJOR)

ifeq ($(OS),Windows_NT)
EXT_EXE=.exe
EXT_DLL=.dll
else
EXT_EXE=
EXT_DLL=.so
endif

ifeq ($(mode),release)
NAME_SUFFIX=
DEFINES += RELEASE
CXXOPTFLAGS=-s -O3
else
NAME_SUFFIX=d
DEFINES += DEBUG
CXXOPTFLAGS=-g
endif

EXECUTABLE=$(EXENAME)$(NAME_SUFFIX)$(EXT_EXE)
OBJDIR=obj$(NAME_SUFFIX)/

CXX=g++
CC=gcc
WINDRES=windres
WINDRESFLAGS=-c 65001 $(addprefix -D,$(DEFINES)) -I"$(CPATH)" -DVERSION_MAJOR=$(VERSION_MAJOR) -DVERSION_MINOR=$(VERSION_MINOR) -DVERSION_BUILD_MAJOR=$(VERSION_BUILD_MAJOR) -DVERSION_BUILD_MINOR=$(VERSION_BUILD_MINOR)
CXXFLAGS=-std=gnu++17 -Wextra -mthreads $(addprefix -D,$(DEFINES)) -DVERSION_MAJOR=$(VERSION_MAJOR) -DVERSION_MINOR=$(VERSION_MINOR) -DVERSION_BUILD_MAJOR=$(VERSION_BUILD_MAJOR) -DVERSION_BUILD_MINOR=$(VERSION_BUILD_MINOR) -DVERSION_STRING=\"$(VERSION_STRING)\"
CFLAGS=-Wextra -mthreads $(addprefix -D,$(DEFINES))
LDFLAGS=-L. -lpcre2-8 -lpcre2-16 -lwxbase33u$(NAME_SUFFIX) -lwxmsw33u$(NAME_SUFFIX)_core -lwxmsw33u$(NAME_SUFFIX)_aui -lwxbase33u$(NAME_SUFFIX)_xml -lwxbase33u$(NAME_SUFFIX)_net -lwxmsw33u$(NAME_SUFFIX)_webview -lwxmsw33u$(NAME_SUFFIX)_stc -lfmt -lole32 -loleaut32 -loleacc -llua -ltidy -lwinhttp -mthreads -mwindows -Wl,--allow-multiple-definition

SRCS=$(wildcard src/common/*.cpp) $(wildcard src/app/*.cpp) $(wildcard src/console/*.cpp) $(wildcard src/text/*.cpp) $(wildcard src/agent/*.cpp) $(wildcard src/lua/binding/*.cpp) $(wildcard src/lua/app/*.cpp)
# Third-party code in C: md4c 0.6.0 (https://github.com/mity/md4c)
CSRCS=$(wildcard src/md4c/*.c)
RCSRCS=$(wildcard src/app/*.rc)
MDSRCS=$(wildcard doc/*.md)
OBJS=$(addprefix $(OBJDIR),$(SRCS:.cpp=.o)) $(addprefix $(OBJDIR),$(CSRCS:.c=.o))
RCOBJS=$(addprefix $(OBJDIR)rsrc/,$(RCSRCS:.rc=.o))
MDOBJS=$(MDSRCS:.md=.html)
PERCENT=%

all: $(EXECUTABLE)

.PHONY: $(EXECUTABLE)

clean:
	rm -r $(OBJDIR)

doc: $(MDOBJS) doc/scripting-reference.md

$(EXECUTABLE): $(RCOBJS) $(OBJS)
	$(CXX) $(CXXFLAGS) $(CXXOPTFLAGS) -o $@ $^ $(LDFLAGS)

# -MMD writes a .d file next to each .o listing the headers it includes (system headers excluded),
# -MP adds empty rules for those headers so that deleting/renaming a header doesn't break the build.
$(OBJDIR)%.o: %.cpp
	mkdir.exe -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(CXXOPTFLAGS) -MMD -MP -c -o $@ $<

$(OBJDIR)%.o: %.c
	mkdir.exe -p $(dir $@)
	$(CC) $(CFLAGS) $(CXXOPTFLAGS) -MMD -MP -c -o $@ $<

-include $(OBJS:.o=.d)

$(OBJDIR)rsrc/%.o: %.rc
	mkdir.exe -p $(dir $@)
	$(WINDRES) $(WINDRESFLAGS) -o $@ $<

doc/scripting-reference.md: gendoc.lua doc/scripting-reference.mdg $(SRCS)
	lua gendoc.lua $^ $@

doc/%.html: doc/%.md
	pandoc -t html5 -f gfm --standalone -o $@ $<

