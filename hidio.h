#pragma once
#include <string>
#include <vector>

/* Reads the settings block (command 0x11, report 4). Returns false if no mouse. */
bool ReadConfig(std::vector<unsigned char>& cfg);
bool WriteConfig(std::vector<unsigned char> cfg);
