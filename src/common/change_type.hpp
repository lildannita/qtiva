#pragma once

namespace qtiva::common {
// ChangeType describes *how* a value was changed, for actions like changeValue
enum class ChangeType {
    Up,
    DblUp,
    Down,
    DblDown,
    SingleStepAdd,
    SingleStepSub,
    PageStepAdd,
    PageStepSub,
    ToMinimum,
    ToMaximum,
};
} // namespace qtiva::common
