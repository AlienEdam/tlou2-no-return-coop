#pragma once
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace release_version_tests {
inline int Run(const std::string& revision, const char* pluginPath) {
    std::ifstream plugin(pluginPath, std::ios::binary);
    if (!plugin) return 1;
    const std::string image{std::istreambuf_iterator<char>(plugin), std::istreambuf_iterator<char>()};
    const std::string prefix = "{\"build\":\"standalone-" + revision + "\",";
    // Each of the four JSON writers embeds its first fragment in the linked ASI.
    for (const char* field : {"\"state\":\"running\",", "\"state\":\"retail_binding_refused\",",
                              "\"state\":\"", "\"role\":\""}) {
        std::string fragment = prefix + field;
        if (fragment.back() == '"') fragment.push_back('\0');  // The next field value is supplied at runtime.
        if (image.find(fragment) == std::string::npos) {
            std::cerr << "Missing release identity in plugin JSON fragment " << field << '\n';
            return 1;
        }
    }
    std::cout << "PASS " << revision << " plugin status and movement JSON use the release version\n";
    return 0;
}
}
