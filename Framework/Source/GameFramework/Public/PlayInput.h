#pragma once
// @je-contract: Docs/Architecture/Contracts/input.md | @je-adr: 0014, 0019, 0040
#include "PlayTypes.h"
#include "InputSnapshot.h"
namespace JetEngine::GameFramework {
class PlayObject;
class PlayInputView final {
    friend class PlayObject;
    friend class Detail::PlayWorldState;

public:
    PlayInputView() = default;
    // Copies the committed sample. Expired access leaves out unchanged. The
    // view ends with its enclosing invocation; copied snapshots own no rights.
    Core::RuntimeResult ReadSnapshot(Application::InputSnapshot& out) const;

private:
    Detail::AccessKey key_{};
};
}
