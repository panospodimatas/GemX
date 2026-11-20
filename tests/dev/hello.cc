// hello.cc - the dev0 gate's C++ program: the standard library, exceptions (the NetBSD edition's N9f; GemX X9e)
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

int main()
{
    std::map<std::string, int> words;
    for (const char *w : { "gem", "bsd", "gem" })
        ++words[w];
    std::vector<int> v{ 3, 1, 2 };
    int caught = 0;
    try {
        throw std::runtime_error("thrown");
    } catch (const std::exception &e) {
        caught = std::string(e.what()) == "thrown";
    }
    std::cout << "HELLOPP: gem " << words["gem"] << ", bsd " << words["bsd"] << ", " << v.size()
              << " numbers, caught " << caught << std::endl;
    return 0;
}
