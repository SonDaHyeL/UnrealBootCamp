#include "Presentation/Sound/SoundScape.h"

#include <algorithm>
#include <cmath>

#include "Core/Paths.h"
#include "Platform/Audio.h"

namespace vc::presentation
{
    namespace
    {
        constexpr float kFollowPerSec = 2.5f;   // 목표 크기를 따라가는 빠르기 (클수록 빨리)
        constexpr float kMaxPan = 0.8f;         // 화면 끝에서도 한쪽으로만 들리지 않게
        constexpr float kStartGain = 0.03f;     // 한 번씩 트는 소리: 이만큼은 커져야 새로 튼다 (멀리서 막 들어올 때 바로 끊기지 않게)

        float Smoothstep(float t)
        {
            t = std::clamp(t, 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }
    }

    float NightWeight(float hour)
    {
        hour = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
        if (hour >= 20.0f || hour < 5.0f) return 1.0f;
        if (hour >= 18.0f) return (hour - 18.0f) / 2.0f;     // 노을
        if (hour < 7.0f)   return 1.0f - (hour - 5.0f) / 2.0f;   // 새벽
        return 0.0f;
    }

    void SoundScape::Init(platform::Audio& audio, std::vector<AmbientDef> defs)
    {
        m_emitters.clear();
        for (AmbientDef& def : defs)
        {
            std::vector<std::string> paths;
            for (const std::string& file : def.files) paths.push_back(core::AssetPath(file));
            const bool oneShot = def.IsOneShot();
            const int loop = audio.AddLoop(paths, !oneShot);
            if (loop < 0) continue;   // 파일이 하나도 없으면 그 소리만 빠진다
            Emitter emitter;
            emitter.def = std::move(def);
            emitter.loop = loop;
            emitter.oneShot = oneShot;
            m_emitters.push_back(std::move(emitter));
        }
    }

    void SoundScape::UpdateOneShot(platform::Audio& audio, Emitter& e, double dt)
    {
        const bool busy = audio.IsBusy(e.loop);
        if (e.wasBusy && !busy)   // 방금 끝났다 → 잠깐 쉰다 (같은 소리가 숨 쉴 틈 없이 이어지지 않게)
        {
            const float lo = std::min(e.def.gapMinSec, e.def.gapMaxSec);
            const float hi = std::max(e.def.gapMinSec, e.def.gapMaxSec);
            e.waitLeft = std::uniform_real_distribution<double>(lo, hi)(m_rng);
        }
        e.wasBusy = busy;
        if (busy) return;

        e.waitLeft = std::max(0.0, e.waitLeft - dt);
        if (e.waitLeft > 0.0 || e.gain < kStartGain) return;   // 쉬는 중이거나, 아직 들릴 만큼 가깝지 않다

        // 고르기: 여럿이면 바로 전과 다른 것으로 (같은 새소리가 두 번 연달아 나오지 않게)
        const int count = audio.GetVariantCount(e.loop);
        int variant = 0;
        if (count > 1)
        {
            variant = std::uniform_int_distribution<int>(0, count - 2)(m_rng);
            if (variant >= e.lastVariant && e.lastVariant >= 0) ++variant;
        }
        if (audio.PlayOnce(e.loop, variant))
        {
            e.lastVariant = variant;
            e.wasBusy = true;
        }
    }

    void SoundScape::Update(platform::Audio& audio, const SoundListener& in, double dt)
    {
        const float night = NightWeight(in.hour);
        const float follow = std::min(1.0f, static_cast<float>(dt) * kFollowPerSec);

        for (Emitter& e : m_emitters)
        {
            const AmbientDef& def = e.def;

            // 언제
            float target = def.volume;
            if (def.time == SoundTime::Night) target *= night;
            else if (def.time == SoundTime::Day) target *= 1.0f - night;

            // 어디서: 거리에 따라 작아지고, 듣는 곳 기준 좌우로
            bool present = true;   // 따라갈 대상(새 · 용)이 지금 있나
            float x = in.fireX;
            switch (def.anchor)
            {
            case SoundAnchor::LeftEdge:  x = in.contentLeft; break;
            case SoundAnchor::RightEdge: x = in.contentRight; break;
            case SoundAnchor::Birds:     present = in.birdsFlying;  x = in.birdsX; break;
            case SoundAnchor::Dragon:    present = in.dragonFlying; x = in.dragonX; break;
            default: break;
            }

            if (!present)
            {
                target = 0.0f;   // 날아가 버렸으면 그 자리에서 서서히 사라진다 (pan은 그대로)
            }
            else if (def.anchor == SoundAnchor::Global)
            {
                e.pan = 0.0f;
            }
            else
            {
                x += def.offset;
                const float distance = std::abs(x - in.listenerX);
                target *= Smoothstep(1.0f - distance / std::max(1.0f, def.radius));
                e.pan = std::clamp((x - in.listenerX) / std::max(1.0f, in.halfWidth), -1.0f, 1.0f) * kMaxPan;
            }
            if (in.flaring) target *= def.flareBoost;

            e.gain += (target - e.gain) * follow;
            audio.SetLoop(e.loop, e.gain, e.pan);

            if (e.oneShot) UpdateOneShot(audio, e, dt);
        }
    }
}
