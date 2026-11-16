#include "rest_mode.h"

namespace synthux {
namespace rest {

namespace {
Activity    activity;
AudioShared audio;
} // namespace

Activity& GetActivity()
{
    return activity;
}

AudioShared& GetAudio()
{
    return audio;
}

} // namespace rest
} // namespace synthux
