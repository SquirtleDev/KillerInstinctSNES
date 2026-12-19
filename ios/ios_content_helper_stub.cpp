// iOS stub for content_helper.cpp: fork/exec of a helper process is not
// possible inside an iOS app sandbox. Content preparation that needs a
// helper fails cleanly instead of failing to compile/link.
#include <filesystem>
#include <vector>

namespace snesrecomp {
int RunContentHelper(const std::filesystem::path&,
                     const std::vector<std::filesystem::path>&,
                     const std::filesystem::path&,
                     const std::filesystem::path&,
                     void (*)(void)) {
  return 1;
}
}  // namespace snesrecomp
