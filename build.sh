#!/bin/bash
clang++ -ggdb -Wall -Wextra -Werror -std=c++23 -ftemplate-backtrace-limit=0 -osolver solver.cpp