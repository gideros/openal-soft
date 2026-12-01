
#include "config.h"

#include <stddef.h>

#include "almalloc.h"
#include "alspan.h"
#include "base.h"
#include "core/bufferline.h"
#include "intrusive_ptr.h"
#include "core/context.h"
#include "core/devformat.h"
#include "core/device.h"
#include "core/effectslot.h"

struct ContextBase;
struct DeviceBase;
struct EffectSlot;


namespace {

struct NullState final : public EffectState {
    NullState();
    ~NullState() override;

    void deviceUpdate(const DeviceBase *device, const Buffer &buffer) override;
    void update(const ContextBase *context, const EffectSlot *slot, const EffectProps *props,
        const EffectTarget target) override;
    void process(const size_t samplesToDo, const al::span<const FloatBufferLine> samplesIn,
        const al::span<FloatBufferLine> samplesOut) override;

    DEF_NEWDEL(NullState)
};

/* This constructs the effect state. It's called when the object is first
 * created.
 */
NullState::NullState() = default;

/* This destructs the effect state. It's called only when the effect instance
 * is no longer used.
 */
NullState::~NullState() = default;

/* This updates the device-dependant effect state. This is called on state
 * initialization and any time the device parameters (e.g. playback frequency,
 * format) have been changed. Will always be followed by a call to the update
 * method, if successful.
 */
void NullState::deviceUpdate(const DeviceBase* /*device*/, const Buffer& /*buffer*/)
{
}

/* This updates the effect state with new properties. This is called any time
 * the effect is (re)loaded into a slot.
 */
void NullState::update(const ContextBase* /*context*/, const EffectSlot* /*slot*/,
    const EffectProps* /*props*/, const EffectTarget /*target*/)
{
}

/* This processes the effect state, for the given number of samples from the
 * input to the output buffer. The result should be added to the output buffer,
 * not replace it.
 */
void NullState::process(const size_t/*samplesToDo*/,
    const al::span<const FloatBufferLine> /*samplesIn*/,
    const al::span<FloatBufferLine> /*samplesOut*/)
{
}


struct NullStateFactory final : public EffectStateFactory {
    al::intrusive_ptr<EffectState> create() override;
};

/* Creates EffectState objects of the appropriate type. */
al::intrusive_ptr<EffectState> NullStateFactory::create()
{ return al::intrusive_ptr<EffectState>{new NullState{}}; }

} // namespace

EffectStateFactory *NullStateFactory_getFactory()
{
    static NullStateFactory NullFactory{};
    return &NullFactory;
}

/* This constructs the effect state. It's called when the object is first
 * created.
 */
UserEffectState::UserEffectState() = default;

/* This destructs the effect state. It's called only when the effect instance
 * is no longer used.
 */
UserEffectState::~UserEffectState() {
    if (context)
        hooks->destroyContext(context);
}

/* This updates the device-dependant effect state. This is called on state
 * initialization and any time the device parameters (e.g. playback frequency,
 * format) have been changed. Will always be followed by a call to the update
 * method, if successful.
 */
void UserEffectState::deviceUpdate(const DeviceBase* /*device*/, const Buffer& /*buffer*/)
{
    for(auto &gain : mGains)
    {
        std::fill(std::begin(gain.Current), std::end(gain.Current), 0.0f);
        std::fill(std::begin(gain.Target), std::end(gain.Target), 0.0f);
    }
}

/* This updates the effect state with new properties. This is called any time
 * the effect is (re)loaded into a slot.
 */
void UserEffectState::update(const ContextBase* bcontext, const EffectSlot* slot,
    const EffectProps* props, const EffectTarget target)
{
    mOutTarget = target.Main->Buffer;
    auto set_gains = [slot,target](auto &chan, al::span<const float,MaxAmbiChannels> coeffs)
    { ComputePanGains(target.Main, coeffs.data(), slot->Gain, chan.Target); };
    SetAmbiPanIdentity(std::begin(mGains), slot->Wet.Buffer.size(), set_gains);

    if (hooks) {
        if (!context)
            context=hooks->createContext();
        const DeviceBase *device{bcontext->mDevice};
        auto frequency = static_cast<float>(device->Frequency);
        hooks->setAudioSettings(context,frequency,props->User.Params);
    }
}

/* This processes the effect state, for the given number of samples from the
 * input to the output buffer. The result should be added to the output buffer,
 * not replace it.
 */
void UserEffectState::process(const size_t samplesToDo,
    const al::span<const FloatBufferLine> samplesIn,
    const al::span<FloatBufferLine> samplesOut)
{
    if (hooks&&context) {
        alignas(16) FloatBufferLine mSampleBuffer{};
        const al::span<float> buffer{mSampleBuffer.data(), samplesToDo};
        int channel=0;
        for(const auto &input : samplesIn)
        {
            size_t done=hooks->process(context,channel,input.data(),samplesToDo,buffer.data());
            MixSamples(buffer, samplesOut, mGains[channel].Current, mGains[channel].Target, done, 0u);
            ++channel;
        }
    }
}

namespace {

struct UserEffectStateFactory final : public EffectStateFactory {
    al::intrusive_ptr<EffectState> create() override;
};

/* Creates EffectState objects of the appropriate type. */
al::intrusive_ptr<EffectState> UserEffectStateFactory::create()
{ return al::intrusive_ptr<EffectState>{new UserEffectState{}}; }

} // namespace

EffectStateFactory *UserEffectStateFactory_getFactory()
{
    static UserEffectStateFactory UserEffectFactory{};
    return &UserEffectFactory;
}
