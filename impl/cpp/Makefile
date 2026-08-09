# Builds the single `runner` binary. See spec/CONTRACT.md for the CLI/output
# contract every language's runner has to meet.
#
# If this fails with dozens of errors inside <vector>/<type_traits> — errors in the
# SDK's own headers, not in our code — the toolchain is mismatched, not the source.
# It means Apple clang is being pointed at a newer macOS SDK than it understands.
# Build with a self-consistent toolchain instead:
#
#   make CXX=/opt/homebrew/opt/llvm/bin/clang++
#
# Reproduced on this machine 2026-08-09: bare `c++` exits 1 on a three-line program
# that includes <vector>; Homebrew LLVM 20 compiles the full runner with zero warnings
# under -Wall -Wextra -Werror.
CXX ?= c++
CXXSTD := -std=c++20
WARN := -Wall -Wextra -Werror

SRCS := main.cpp json.cpp common.cpp sorting.cpp arithmetic.cpp backtracking.cpp \
        dp.cpp greedy.cpp graph.cpp shortest_path.cpp mst.cpp flow.cpp \
        problems.cpp problems2.cpp problems3.cpp problems4.cpp
OBJDIR := build
RELEASE_OBJS := $(SRCS:%.cpp=$(OBJDIR)/release/%.o)
DEBUG_OBJS := $(SRCS:%.cpp=$(OBJDIR)/debug/%.o)

BIN := runner
DEBUG_BIN := runner-debug

.PHONY: all debug clean

all: $(BIN)

$(BIN): $(RELEASE_OBJS)
	$(CXX) $(CXXSTD) $(WARN) -O2 -o $@ $^

$(OBJDIR)/release/%.o: %.cpp *.hpp
	@mkdir -p $(OBJDIR)/release
	$(CXX) $(CXXSTD) $(WARN) -O2 -c $< -o $@

debug: $(DEBUG_BIN)

$(DEBUG_BIN): $(DEBUG_OBJS)
	$(CXX) $(CXXSTD) $(WARN) -fsanitize=address,undefined -g -O0 -o $@ $^

$(OBJDIR)/debug/%.o: %.cpp *.hpp
	@mkdir -p $(OBJDIR)/debug
	$(CXX) $(CXXSTD) $(WARN) -fsanitize=address,undefined -g -O0 -c $< -o $@

clean:
	rm -rf $(OBJDIR) $(BIN) $(DEBUG_BIN)
