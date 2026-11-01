#include "Common_3/Utilities/Interfaces/IFileSystem.h"
void ReadCookedBytes(const char* validatedRelativePath) {
    FileStream stream{};
    if (fsOpenStreamFromPath(RD_OTHER_FILES, validatedRelativePath, FM_READ, &stream)) {
        char chunk[16];
        fsReadFromStream(&stream, chunk, sizeof(chunk));
        fsCloseStream(&stream);
    }
}
