#include "Common_3/Utilities/Interfaces/IFileSystem.h"
void WriteCooked(const char* path) {
    FileStream stream{};
    fsOpenStreamFromPath(RD_OTHER_FILES, path, FM_WRITE, &stream);
}
