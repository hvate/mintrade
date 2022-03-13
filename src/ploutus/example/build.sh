
#!/bin/bash

g++ -std=gnu++11 -Wall ../log/logger_t.cpp logger_test.cpp -o logger_test -lboost_system -lboost_filesystem -lpthread -lm 
