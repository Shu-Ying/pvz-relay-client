namespace
{
constexpr int PrototypeEntranceTicks = 150;
constexpr int PrototypeSummonTicks = 50;
constexpr int PrototypeArrivalTicks = PrototypeEntranceTicks + PrototypeSummonTicks;
constexpr float PrototypeOffscreenLift = -900.0f;

enum class PrototypeMotion
{
    Enter, Summon, Battle, Exposed, Exit, Transit
};

PrototypeMotion GetPrototypeMotion(int age, int tick, int window, int travel)
{
    if (age <= PrototypeEntranceTicks)
        return PrototypeMotion::Enter;
    if (age <= PrototypeArrivalTicks)
        return PrototypeMotion::Summon;
    if (window > 0 && travel == 0)
        return PrototypeMotion::Exposed;
    if (window > 0 && travel > 0)
    {
        if (tick <= 200)
            return PrototypeMotion::Exit;
        if (tick <= 200 + travel)
            return PrototypeMotion::Transit;
        return PrototypeMotion::Enter;
    }
    if (tick <= 1)
        return PrototypeMotion::Summon;
    return PrototypeMotion::Battle;
}

float ComputePrototypeStageLift(int age, int tick, int window, int travelTicks)
{
    auto ease = [](float f)
    {
        f = std::clamp(f, 0.0f, 1.0f);
        return f * f * (3.0f - 2.0f * f);
    };
    if (age <= PrototypeEntranceTicks)
        return PrototypeOffscreenLift * (1.0f - ease(age / static_cast<float>(PrototypeEntranceTicks)));
    if (window > 0 && travelTicks > 0)
    {
        if (tick <= 200)
            return PrototypeOffscreenLift * ease(tick / 200.0f);
        if (tick <= 200 + travelTicks)
            return PrototypeOffscreenLift;
        return PrototypeOffscreenLift * (1.0f - ease((tick - 200 - travelTicks) / 200.0f));
    }
    return 0.0f;
}
}

bool Zombie::IsPrototypePuppeteerUnit() const
{
    const auto* st = PuppeteerSideTable::TryGet(*this);
    return st && (st->boss == 1 || st->boss == 11) &&
        ((mApp && mApp->mAugmentTestActive) || st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER);
}

float Zombie::GetPrototypeStageLift() const
{
    const auto* st = PuppeteerSideTable::TryGet(*this);
    if (!st || st->boss != 1)
        return 0.0f;
    return ComputePrototypeStageLift(mZombieAge, st->tick, st->window, st->travelTicks);
}

bool Zombie::IsPrototypeTransit() const
{
    const auto* st = PuppeteerSideTable::TryGet(*this);
    if (!st || st->boss != 1)
        return false;
    return GetPrototypeMotion(mZombieAge, st->tick, st->window, st->travelTicks) == PrototypeMotion::Transit;
}

bool Zombie::PrototypeVulnerable() const
{
    if (mDead || mBodyHealth <= 0)
        return false;
    const auto* st = PuppeteerSideTable::TryGet(*this);
    if (!st)
        return false;
    if (st->boss == 1)
        return (st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER)
            ? (!st->departing && mZombieAge > PrototypeArrivalTicks && st->window > 0 && st->travelTicks == 0)
            : (st->window > 0 && st->travelTicks == 0);
    return st->boss == 11;
}

void Zombie::ResetPrototypePull(int index)
{
    auto* st = PuppeteerSideTable::TryGet(*this);
    if(!st || !st->pullMoving[index]) return;
    st->pullMoving[index]=false;
    const int from=st->pullFrom[index];
    for(int j=0;j<3;++j)
    {
        if(!st->pullMembers[index][j]) continue;
        auto* q=mBoard->mPlants.DataArrayTryToGet(st->pullMembers[index][j]);
        if(!q || q->mDead || q->mPlantCol!=from%MAX_GRID_SIZE_X ||
           q->mRow!=from/MAX_GRID_SIZE_X) continue;
        const int ox=q->mX,oy=q->mY;
        q->mX=st->pullOriginalX[index][j];
        q->mY=st->pullOriginalY[index][j];
        if(auto* sleep=mApp->ReanimationTryToGet(q->mSleepingReanimID))
        {
            sleep->mOverlayMatrix.m02+=q->mX-ox;
            sleep->mOverlayMatrix.m12+=q->mY-oy;
        }
        if(q->mSeedType==SEED_PLANTERN)
            if(auto* light=mApp->ParticleTryToGet(q->mParticleID))
                light->SystemMove(q->mX+40.0f,q->mY+40.0f);
        q->UpdateReanim(false);
    }
}

void Zombie::CancelPrototypePulls()
{
    auto* st = PuppeteerSideTable::TryGet(*this);
    if(!st) return;
    for(int i=0;i<st->pullCount;++i)
        ResetPrototypePull(i);
    st->pullCount=0;
}

void Zombie::UpdatePrototypeBoss()
{
    const int maxPuppetHp = ActiveGameConfig::PuppeteerPuppetHp();
    const int networkVisitTicks = ActiveGameConfig::PuppeteerVisitDurationTicks();
    const int exposedWindowTicks = ActiveGameConfig::PuppeteerExposedWindowTicks();
    const int networkSummonInterval = ActiveGameConfig::PuppeteerSummonIntervalTicks();
    auto* st = PuppeteerSideTable::TryGet(*this);
    if (!st || mApp->mGameScene != SCENE_PLAYING || st->departureReady)
        return;
    if (mJustGotShotCounter > 0)
        --mJustGotShotCounter;
    if (mZombieType == ZombieType::ZOMBIE_PUPPETEER)
    {
        mIceTrapCounter = 0;
        mButteredCounter = 0;
        mChilledCounter = 0;
        mPlantStunTimer = 0;
        mElementReactions.mShockParalyzeTimer = 0;
        mYuckyFace = false;
        mYuckyFaceCounter = 0;
    }
    else
    {
        if (kelpSlowTimer > 0)
            --kelpSlowTimer;
        if (spikeSlowTimer > 0)
            --spikeSlowTimer;
        if (mPlantStunTimer > 0 && --mPlantStunTimer == 0)
            UpdateAnimSpeed();
        if (mElementReactions.mShockParalyzeTimer > 0 && --mElementReactions.mShockParalyzeTimer == 0)
            UpdateAnimSpeed();
        if (mIceTrapCounter > 0)
        {
            --mIceTrapCounter;
            if (mElement.IsActive(ElementType::Ice))
                mElement.ticks = mIceTrapCounter;
            if (mIceTrapCounter == 0)
            {
                AddAttachedParticle(75, 106, ParticleEffect::PARTICLE_ICE_TRAP_RELEASE);
                FinishFreeze();
                if (mDead || IsDeadOrDying())
                    return;
            }
        }
        if (mChilledCounter > 0 && --mChilledCounter == 0)
            UpdateAnimSpeed();
        if (mButteredCounter > 0 && --mButteredCounter == 0)
            RemoveButter();
        if (mYuckyFace)
        {
            ++mYuckyFaceCounter;
            if (mYuckyFaceCounter >= 120)
            {
                mYuckyFace = false;
                mYuckyFaceCounter = 0;
            }
        }
    }
    if (mElementReactions.mShockedVulnTimer > 0)
        --mElementReactions.mShockedVulnTimer;
    if (mElementReactions.mShockOverloadCd > 0)
        --mElementReactions.mShockOverloadCd;
    if (mElementReactions.mShockCdTimer > 0)
        --mElementReactions.mShockCdTimer;
    if (mElementReactions.mSuperconductCd > 0)
        --mElementReactions.mSuperconductCd;
    if (mElementReactions.mOverloadCd > 0)
        --mElementReactions.mOverloadCd;
    if (mElementReactions.mElectroCorrodeCd > 0)
        --mElementReactions.mElectroCorrodeCd;
    if (mElementReactions.mFrostPoisonCd > 0)
        --mElementReactions.mFrostPoisonCd;
    if (mElementReactions.mPyroPoisonCd > 0)
        --mElementReactions.mPyroPoisonCd;
    if (mElementReactions.mPyroPoisonDotTimer > 0)
    {
        --mElementReactions.mPyroPoisonDotTimer;
        mElementReactions.mPyroPoisonDotAccum += 20;
        const int aDotDmg = mElementReactions.mPyroPoisonDotAccum / 100;
        mElementReactions.mPyroPoisonDotAccum %= 100;
        const auto aSource = static_cast<SeedType>(mElementReactions.mPyroSource);
        const int anOwner = mElementReactions.mPyroOwner;
        const auto coopOp = mElementReactions.mPyroCoopOperator;
        if (!mElementReactions.IsPyroDotActive())
            mElementReactions.EndPyroDot();
        if (aDotDmg > 0 && mBodyHealth > 0)
        {
            LawnApp::CoopOperatorScope coopScope(*mApp, coopOp);
            constexpr unsigned int aDotFlags = (1U << DAMAGE_BYPASSES_SHIELD) |
                (1U << DAMAGE_DOESNT_CAUSE_FLASH) | (1U << DAMAGE_PYRO_TICK);
            TakeDamage(aDotDmg, aDotFlags, aSource, DamageTag::Normal, anOwner, 0, 0, -1, 0, false, -1, 0, true);
            if (mDead)
                return;
        }
    }
    if (mCorrodedTimer > 0 && --mCorrodedTimer == 0)
    {
        mCorrodeBonusPercent = 0;
        mCorrodeArmorExtraPercent = 0;
    }
    if (mBodyHealth > 0)
    {
        UpdateElement();
        if (mDead)
            return;
    }
    st = PuppeteerSideTable::TryGet(*this);
    if (!st)
        return;
    if ((st->boss == 1 || st->boss == 11) && mBodyHealth <= 0)
    {
        auto* body = mApp->ReanimationTryToGet(mBodyReanimID);
        if (body && body->TrackExists("anim_death"))
        {
            if (st->boss == 1)
                CancelPrototypePulls();
            int start = 0, count = 0;
            body->GetFramesForLayer("anim_death", start, count);
            if (body->mFrameStart != start || body->mFrameCount != count)
            {
                StopEating();
                body->PlayReanim("anim_death", ReanimLoopType::REANIM_PLAY_ONCE_AND_HOLD, 0, 12.0f);
                st->tick = 0;
            }
            ++st->tick;
            UpdateReanim();
            if (st->tick < std::max(1, (count * 100 + 11) / 12))
                return;
        }
        mApp->AddPvzpParticle(mPosX+40,mPosY+55,mRenderOrder+1,PARTICLE_PUFF_SPLAT);
        DieNoLoot();
        return;
    }
    ++st->tick;
    const int t = st->tick;
    const int role = st->boss;
    auto place = [](Zombie* z, int col)
    {
        z->mPosX = static_cast<float>(z->mBoard->GridToPixelX(col, z->mRow));
        z->mX = static_cast<int>(z->mPosX);
    };
    auto spawn = [&](int kind, int col, int hp) -> bool
    {
        if (!mBoard->mZombies.HasCapacity())
            return false;
        const auto type = kind == 11 ? ZOMBIE_PUPPET : ZOMBIE_NORMAL;
        Zombie::PreloadZombieResources(type);
        const uint64_t parentGen = st->generation;
        const bool parentNet = st->network;
        auto* z = mBoard->AddZombieInRow(type, mRow,
            kind == 11 ? ZOMBIE_WAVE_PUPPETEER : ZOMBIE_WAVE_DEBUG);
        if (!z) return false;
        auto& zst = PuppeteerSideTable::GetOrCreate(*z);
        zst.generation = parentGen;
        zst.network = parentNet && kind == 11;
        zst.boss = kind;
        zst.parent = mBoard->ZombieGetID(this);
        if (hp > 0)
            z->mBodyHealth = z->mBodyMaxHealth = hp;
        place(z, col);
        st = PuppeteerSideTable::TryGet(*this);
        return true;
    };
    if (role == 1 || role == 11)
    {
        ++mZombieAge;
        if (auto* body = mApp->ReanimationTryToGet(mBodyReanimID))
        {
            const char* clip = "anim_idle";
            const char* fallback = "anim_idle";
            if (role == 11)
            {
                const int active = t - 100;
                const bool returning = active >= 2320 ||
                    (active >= 0 && active % 1160 >= 1040);
                const int roundTick = active < 1160 ? active : active - 1160;
                const float remainingX = st->endX - mPosX;
                const float remainingY = st->endY - mPosY;
                const bool moving = t <= 100 ||
                    (active >= 0 && active < 2320 && roundTick >= 320 &&
                     roundTick < 1040 && !IsImmobilizied() &&
                     remainingX * remainingX + remainingY * remainingY > 1.0f);
                clip = returning && body->TrackExists("anim_return") ? "anim_return" :
                    (mIsEating ? "anim_eat" : (moving ? "anim_walk" : "anim_idle"));
            }
            else
            {
                if (st->pullCount > 0 && !st->departing &&
                    st->window == 0 && body->TrackExists("anim_pull"))
                    clip = "anim_pull";
                else switch (GetPrototypeMotion(mZombieAge,t,st->window,st->travelTicks))
                {
                case PrototypeMotion::Enter: clip = "anim_enter"; break;
                case PrototypeMotion::Summon: clip = "anim_summon"; fallback = "anim_idle2"; break;
                case PrototypeMotion::Exposed: clip = "anim_exposed"; break;
                case PrototypeMotion::Exit:
                case PrototypeMotion::Transit: clip = "anim_exit"; break;
                case PrototypeMotion::Battle: clip = "anim_idle"; fallback = "anim_idle2"; break;
                }
            }
            if (!body->TrackExists(clip))
                clip = fallback;
            if (!body->TrackExists(clip))
                clip = "anim_idle";
            if (body->TrackExists(clip))
            {
                int start = 0, count = 0;
                body->GetFramesForLayer(clip, start, count);
                const float targetRate = (role == 11 && IsImmobilizied()) ? 0.0f
                    : (role == 11 && mIsEating ? 36.0f : 12.0f) * (IsMovingAtChilledSpeed() ? 0.5f : 1.0f);
                if (body->mFrameStart != start || body->mFrameCount != count)
                    body->PlayReanim(clip, ReanimLoopType::REANIM_LOOP,
                        role == 11 ? 12 : 0, targetRate);
                else
                    body->mAnimRate = targetRate;
            }
        }
        UpdateReanim();
    }
    if (mBodyHealth <= 0)
    {
        mApp->AddPvzpParticle(mPosX+40,mPosY+55,mRenderOrder+1,PARTICLE_PUFF_SPLAT);
        DieNoLoot();
        return;
    }
    auto destination = [&](Zombie* z,int c,int r)
    {
        auto* zst = PuppeteerSideTable::TryGet(*z);
        if (!zst) return;
        zst->startX=z->mPosX;
        zst->startY=z->mPosY;
        zst->endX=mBoard->GridToPixelX(c,r);
        zst->endY=mBoard->GetPosYBasedOnRow(zst->endX,r);
    };
    auto travel = [&](Zombie* z,float f)
    {
        auto* zst = PuppeteerSideTable::TryGet(*z);
        if (!zst) return;
        f=std::clamp(f,0.0f,1.0f);
        z->mPosX=zst->startX+(zst->endX-zst->startX)*f;
        z->mPosY=zst->startY+(zst->endY-zst->startY)*f;
        z->mX=static_cast<int>(z->mPosX);
        z->mY=static_cast<int>(z->mPosY);
        float best=100000.0f;
        for(int r=0;r<MAX_GRID_SIZE_Y;++r)
        {
            if(!mBoard->RowCanHaveZombieType(r,ZOMBIE_NORMAL)) continue;
            float d=z->mPosY-mBoard->GetPosYBasedOnRow(z->mPosX,r);
            if(d*d<best) {best=d*d;z->mRow=r;}
        }
        z->mRenderOrder=Board::MakeRenderOrder(RENDER_LAYER_ZOMBIE,z->mRow,4);
    };
    if(role==11)
    {
        auto* parent=mBoard->ZombieTryToGet(st->parent);
        const auto* parentState = parent ? PuppeteerSideTable::TryGet(*parent) : nullptr;
        if(!parent || !parentState || parent->mDead || parent->mBodyHealth<=0 || parentState->window>0)
        {
            DieNoLoot();
            return;
        }
        if(t==1)
        {
            mPosX=parent->mPosX;
            mPosY=parent->mPosY;
            mRow=parent->mRow;
            destination(this,std::max(0,mBoard->PixelToGridXKeepOnBoard(parent->mX+40,parent->mY+40)-2),parent->mRow);
        }
        if(t<=100)
        {
            float f=t/100.0f;
            travel(this,f*f*(3.0f-2.0f*f));
            return;
        }
        const int active=t-100;
        const int roundTick=active<1160?active:active-1160;
        if(active<2320 && roundTick==250)
        {
            int c=2,r=mRow,best=-1;
            for(Plant* p:mBoard->mPlants)
            {
                if(p->mDead || p->mPlantCol>4 ||
                   !mBoard->RowCanHaveZombieType(p->mRow,ZOMBIE_NORMAL)) continue;
                int score=Rand(1000);
                if(score>best) {best=score;c=p->mPlantCol;r=p->mRow;}
            }
            destination(this,c,r);
            st->lastCell=-1;
        }
        if(active<2320 && roundTick==320)
        {
            st->travelTicks=0;
        }
        if(active<2320 && roundTick>=320 && roundTick<1040)
        {
            {
                Plant* prey = !IsImmobilizied() ? FindPlantTarget(ATTACKTYPE_CHEW) : nullptr;
                if(prey && !mMindControlled)
                {
                    StartEating();
                    UpdateAnimSpeed();
                    const int eatInterval = TICKS_BETWEEN_EATS * (IsMovingAtChilledSpeed() ? 4 : 2);
                    if(mZombieAge % eatInterval == 0)
                        EatPlant(prey);
                    if(mDead) return;
                    UpdateTorchwoodBiteDamage();
                    if(auto* anim=mApp->ReanimationTryToGet(mBodyReanimID))
                    {
                        if(anim->ShouldTriggerTimedEvent(0.33f) ||
                           anim->ShouldTriggerTimedEvent(0.83f))
                        {
                            AnimateChewSound();
                            if(mDead) return;
                            AnimateChewEffect();
                        }
                    }
                }
                else
                {
                    StopEating();
                    if(!IsImmobilizied() && (!IsMovingAtChilledSpeed() || (mZombieAge & 1) == 0))
                    {
                        const float dx=st->endX-st->startX;
                        const float dy=st->endY-st->startY;
                        const float distance=std::sqrt(dx*dx+dy*dy);
                        const float duration=std::max(1.0f,distance/0.85f);
                        travel(this,++st->travelTicks/duration);
                    }
                }
            }
        }
        if(active<2320 && roundTick==1040)
        {
            StopEating();
            destination(this,std::max(0,mBoard->PixelToGridXKeepOnBoard(parent->mX+40,parent->mY+40)-2),parent->mRow);
        }
        if(active<2320 && roundTick>=1040)
            travel(this,(roundTick-1040)/120.0f);
        if(active==2320)
        {
            StopEating();
            st->startX=mPosX;
            st->startY=mPosY;
            st->endX=parent->mPosX;
            st->endY=parent->mPosY;
        }
        if(active>=2320)
        {
            float f=std::clamp((active-2320)/120.0f,0.0f,1.0f);
            travel(this,f*f*(3.0f-2.0f*f));
        }
        return;
    }
    if(role==1)
    {
        // Keep the combat clock stopped until the entrance and summon pose finish.
        if (mZombieAge <= PrototypeArrivalTicks)
        {
            st->tick = 0;
            return;
        }
        if (st->network && !st->departing &&
            (mZombieAge >= PrototypeArrivalTicks + networkVisitTicks ||
             mBoard->RelayWavesCleared()))
        {
            for (auto* z : mBoard->mZombies)
            {
                const auto* zst = PuppeteerSideTable::TryGet(*z);
                if (zst && zst->boss == 11 && !z->mDead &&
                    zst->parent == mBoard->ZombieGetID(this))
                {
                    st->puppetHP = std::clamp(z->mBodyHealth, 0, maxPuppetHp);
                    z->DieNoLoot();
                }
            }
            st = PuppeteerSideTable::TryGet(*this);
            if (!st) return;
            CancelPrototypePulls();
            st->puppetSpawnPending = false;
            st->tick = 0;
            st->departing = true;
            st->travelTicks = 250;
            st->window = 650;
            return;
        }
        if ((st->network || mFromWave == ZOMBIE_WAVE_PUPPETEER) && !st->departing &&
            st->window == 0 &&
            (mZombieAge - PrototypeArrivalTicks) % networkSummonInterval == 0)
        {
            Zombie::PreloadZombieResources(ZOMBIE_NORMAL);
            if (mBoard->mZombies.HasCapacity())
            {
                auto* helper = mBoard->AddZombieInRow(
                    ZOMBIE_NORMAL, mRow, ZOMBIE_WAVE_PUPPETEER);
                if (helper)
                    place(helper, 8);
            }
        }
        if(st->network && st->departing)
        {
            if(t>=200)
            {
                st->tick=200;
                st->departureReady=true;
            }
            return;
        }
        if(st->window>0)
        {
            if(st->travelTicks>0)
            {
                if(t>200 && t<=200+st->travelTicks)
                {
                    float f=(t-200)/static_cast<float>(st->travelTicks);
                    travel(this,f*f*(3.0f-2.0f*f));
                }
            }
            if(t>=st->window)
            {
                if (st->travelTicks == 0)
                    st->puppetHP = maxPuppetHp;
                st->window=0;
                st->travelTicks=0;
                st->tick=0;
                ++st->skill;
            }
            return;
        }
        if ((t == 1 || st->puppetSpawnPending) && st->puppetHP > 0)
        {
            const bool spawned = spawn(11, std::max(0, mBoard->PixelToGridXKeepOnBoard(mX + 40, mY + 40) - 2), maxPuppetHp);
            st = PuppeteerSideTable::TryGet(*this);
            if (!st) return;
            if (!spawned)
            {
                st->puppetSpawnPending = true;
                st->tick = 0;
                return;
            }
            st->puppetSpawnPending = false;
            st->tick = 1;
        }
        Zombie* puppet=nullptr;
        for(Zombie* z:mBoard->mZombies)
        {
            const auto* zst = PuppeteerSideTable::TryGet(*z);
            if(zst && zst->boss==11 && !z->mDead && !z->IsDeadOrDying() && z->mBodyHealth > 0 &&
               zst->parent==mBoard->ZombieGetID(this)) puppet=z;
        }
        if(st->tick==1 && puppet) puppet->mBodyHealth=std::clamp(st->puppetHP,1,maxPuppetHp);
        if(!puppet)
        {
            st->puppetHP=0;
            st->puppetSpawnPending=false;
            st->travelTicks=0;
            st->window=exposedWindowTicks;
            st->tick=0;
            CancelPrototypePulls();
            return;
        }
        const int pullTick=t>1160?t-1160:t;
        if(pullTick==180 && Rand(100)<35)
        {
            CancelPrototypePulls();
            const int wanted=2+Rand(2);
            const int dirs[3][2]={{1,0},{1,1},{1,-1}};
            const int bossCol=mBoard->PixelToGridXKeepOnBoard(mX+40,mY+40);
            for(Plant* p:mBoard->mPlants)
            {
                if(st->pullCount>=wanted) break;
                if(p->mDead || p->mPlantCol>=7 || p->mSeedType==SEED_COBCANNON ||
                   mBoard->IsGoldenSunflower(p) || mBoard->IsGoldenFlowerPot(p)) continue;
                PlantsOnLawn stack{};
                mBoard->GetPlantsOnLawn(p->mPlantCol,p->mRow,&stack);
                if(stack.mNormalPlant &&
                   stack.mNormalPlant->mSeedType==SEED_COBCANNON)
                    continue;
                int from=p->mRow*MAX_GRID_SIZE_X+p->mPlantCol;
                bool used=false;
                for(int i=0;i<st->pullCount;++i)
                    if(st->pullFrom[i]==from || st->pullTo[i]==from) used=true;
                if(used) continue;
                for(int k=0;k<3;++k)
                {
                    int j=(k+st->skill)%3;
                    int c=p->mPlantCol+dirs[j][0],r=p->mRow+dirs[j][1];
                    if(c>bossCol || std::abs(r-mRow)>std::abs(p->mRow-mRow))
                        continue;
                    if(c<0 || c>=MAX_GRID_SIZE_X || r<0 || r>=MAX_GRID_SIZE_Y ||
                       !mBoard->RowCanHaveZombieType(r,ZOMBIE_NORMAL)) continue;
                    int to=r*MAX_GRID_SIZE_X+c;
                    bool occupied=false;
                    for(Plant* q:mBoard->mPlants)
                        if(!q->mDead && q->mRow==r && q->mPlantCol==c) occupied=true;
                    for(int i=0;i<st->pullCount;++i)
                        if(st->pullTo[i]==to || st->pullFrom[i]==to) occupied=true;
                    if(occupied || !mBoard->MoveSuperGloveStack(p,c,r,true,true)) continue;
                    int i=st->pullCount++;
                    st->pullIDs[i]=mBoard->mPlants.DataArrayGetID(p);
                    st->pullFrom[i]=from;
                    st->pullTo[i]=to;
                    Plant* members[]={stack.mUnderPlant,stack.mNormalPlant,stack.mPumpkinPlant};
                    st->pullMoving[i]=false;
                    for(int m=0;m<3;++m)
                    {
                        auto* q=members[m];
                        st->pullMembers[i][m]=q?mBoard->mPlants.DataArrayGetID(q):0;
                        st->pullOriginalX[i][m]=q?q->mX:0;
                        st->pullOriginalY[i][m]=q?q->mY:0;
                    }
                    break;
                }
            }
        }
        if(pullTick>=240 && pullTick<=330)
        {
            const float u=std::clamp((pullTick-240)/90.0f,0.0f,1.0f);
            const float progress=u*u*(3.0f-2.0f*u);
            for(int i=0;i<st->pullCount;++i)
            {
                const int from=st->pullFrom[i],to=st->pullTo[i];
                if(from==to) continue;
                Plant* anchor=mBoard->mPlants.DataArrayTryToGet(st->pullIDs[i]);
                const int fc=from%MAX_GRID_SIZE_X,fr=from/MAX_GRID_SIZE_X;
                const int tc=to%MAX_GRID_SIZE_X,tr=to/MAX_GRID_SIZE_X;
                bool valid=anchor && !anchor->mDead &&
                    anchor->mPlantCol==fc && anchor->mRow==fr &&
                    mBoard->MoveSuperGloveStack(anchor,tc,tr,true,true);
                for(Plant* q:mBoard->mPlants)
                    if(!q->mDead && q->mPlantCol==tc && q->mRow==tr)
                        valid=false;
                PlantsOnLawn stack{};
                mBoard->GetPlantsOnLawn(fc,fr,&stack);
                Plant* layers[]={stack.mUnderPlant,stack.mNormalPlant,stack.mPumpkinPlant};
                for(int j=0;j<3;++j)
                {
                    const unsigned int id=layers[j]?mBoard->mPlants.DataArrayGetID(layers[j]):0;
                    if(id!=st->pullMembers[i][j]) valid=false;
                }
                if(!valid || pullTick==330)
                    ResetPrototypePull(i);
                else
                {
                    if (!st->pullMoving[i])
                    {
                        for (int j=0;j<3;++j)
                        {
                            if (auto* member=layers[j])
                            {
                                st->pullOriginalX[i][j]=member->mX;
                                st->pullOriginalY[i][j]=member->mY;
                            }
                        }
                    }
                    st->pullMoving[i]=true;
                    const int dx=mBoard->GridToPixelX(tc,tr)-mBoard->GridToPixelX(fc,fr);
                    const int dy=mBoard->GridToPixelY(tc,tr)-mBoard->GridToPixelY(fc,fr);
                    for(int j=0;j<3;++j)
                    {
                        Plant* q=layers[j];
                        if(!q || q->mDead) continue;
                        const int ox=q->mX,oy=q->mY;
                        q->mX=st->pullOriginalX[i][j]+static_cast<int>(std::lround(dx*progress));
                        q->mY=st->pullOriginalY[i][j]+static_cast<int>(std::lround(dy*progress));
                        if(auto* sleep=mApp->ReanimationTryToGet(q->mSleepingReanimID))
                        {
                            sleep->mOverlayMatrix.m02+=q->mX-ox;
                            sleep->mOverlayMatrix.m12+=q->mY-oy;
                        }
                        if(q->mSeedType==SEED_PLANTERN)
                            if(auto* light=mApp->ParticleTryToGet(q->mParticleID))
                                light->SystemMove(q->mX+40.0f,q->mY+40.0f);
                        q->UpdateReanim(false);
                    }
                }
                if(!valid)
                {
                    st->pullIDs[i]=0;
                    st->pullTo[i]=from;
                }
            }
        }
        if(pullTick==330)
        {
            for(int i=0;i<st->pullCount;++i)
            {
                int from=st->pullFrom[i],to=st->pullTo[i];
                if(from==to || !st->pullIDs[i]) continue;
                Plant* p=mBoard->mPlants.DataArrayTryToGet(st->pullIDs[i]);
                bool occupied=false;
                for(Plant* q:mBoard->mPlants)
                    if(!q->mDead && q->mRow==to/MAX_GRID_SIZE_X &&
                       q->mPlantCol==to%MAX_GRID_SIZE_X)
                        occupied=true;
                if(!p || p->mDead || occupied ||
                   p->mRow!=from/MAX_GRID_SIZE_X ||
                   p->mPlantCol!=from%MAX_GRID_SIZE_X ||
                   !mBoard->MoveSuperGloveStack(p,to%MAX_GRID_SIZE_X,to/MAX_GRID_SIZE_X,false,true))
                {
                    st->pullIDs[i]=0;
                    st->pullTo[i]=from;
                }
            }
        }
        if(pullTick==350) CancelPrototypePulls();
        const auto* puppetState = PuppeteerSideTable::TryGet(*puppet);
        if(puppetState && puppetState->tick>=2540)
        {
            st->puppetHP=std::clamp(puppet->mBodyHealth,0,maxPuppetHp);
            puppet->DieNoLoot();
            st = PuppeteerSideTable::TryGet(*this);
            if (!st) return;
            st->tick=0;
            CancelPrototypePulls();
            if(st->network)
            {
                // The visit clock, not puppet survival, determines departure.
                return;
            }
            int rows[MAX_GRID_SIZE_Y];
            int count=0;
            for(int r=0;r<MAX_GRID_SIZE_Y;++r)
                if(r!=mRow && std::abs(r-mRow)<=3 &&
                   mBoard->RowCanHaveZombieType(r,ZOMBIE_NORMAL))
                    rows[count++]=r;
            const int row=count>0?rows[Rand(count)]:mRow;
            const int col=5+Rand(4);
            destination(this,col,row);
            const float dx=st->endX-st->startX;
            const float dy=st->endY-st->startY;
            st->travelTicks=std::max(250,
                static_cast<int>(std::ceil(std::sqrt(dx*dx+dy*dy)/0.48f)));
            st->window=400+st->travelTicks;
        }
        return;
    }
}

static float PrototypeStageLift(int age, int tick, int window, int travelTicks)
{
    return ComputePrototypeStageLift(age, tick, window, travelTicks);
}

static void DrawPuppetCharacter(Graphics& g, bool puppet, bool exposed, bool eating, int tick, float health)
{
    struct Pt { float x,y; };
    const float sway=std::sin(tick*(eating?0.0325f:0.065f));
    const float stride=std::sin(tick*0.072f);
    auto poly=[&](std::initializer_list<Pt> pts, Color color)
    {
        g.SetColor(color);
        for(int y=-35;y<=135;++y)
        {
            float xs[32]; int n=0;
            auto a=pts.begin();
            auto b=pts.end()-1;
            for(;a!=pts.end();b=a++)
            {
                if((a->y<=y && b->y>y)||(b->y<=y && a->y>y))
                    if(n<32) xs[n++]=a->x+(y-a->y)*(b->x-a->x)/(b->y-a->y);
            }
            std::sort(xs,xs+n);
            for(int i=0;i+1<n;i+=2)
            {
                int left=static_cast<int>(std::ceil(xs[i]));
                int right=static_cast<int>(std::floor(xs[i+1]));
                if(right>=left) g.FillRect(left,y,right-left+1,1);
            }
        }
    };
    auto oval=[&](float x,float y,float rx,float ry,Color color)
    {
        g.SetColor(color);
        for(int j=-static_cast<int>(ry);j<=ry;++j)
        {
            float w=rx*std::sqrt(std::max(0.0f,1.0f-j*j/(ry*ry)));
            int left=static_cast<int>(std::ceil(x-w));
            int right=static_cast<int>(std::floor(x+w));
            if(right>=left) g.FillRect(left,static_cast<int>(y)+j,right-left+1,1);
        }
    };
    auto line=[&](float x,float y,float X,float Y,Color color)
    {
        g.SetColor(color); g.DrawLineAA(x,y,X,Y);
    };
    const Color ink(39,24,29), gold(218,171,76), glint(255,221,141);
    oval(55,111,38,8,Color(25,19,27,85));
    if(!puppet)
    {
        const float h=exposed?5.0f:sway*1.5f;
        // 靴子与长袍下摆。
        oval(38+stride*3,107,13,7,ink);
        oval(72-stride*3,107,13,7,ink);
        poly({{34,43},{76,43},{91,104},{72,111},{53,102},{29,111},{17,101}},ink);
        poly({{37,46},{73,46},{86,101},{72,106},{53,97},{30,106},{22,99}},Color(83,27,57));
        poly({{47,48},{57,47},{53,97},{31,105}},Color(137,47,78));
        poly({{63,49},{72,47},{85,100},{73,105}},Color(49,24,52));
        line(24,99,31,105,gold);line(31,105,53,97,gold);
        line(53,97,73,105,gold);line(73,105,85,100,gold);
        // 肩部、翻领和胸针。
        poly({{35,28+h},{73,28+h},{85,44},{69,75},{42,75},{25,44}},ink);
        poly({{36,31+h},{72,31+h},{80,44},{66,71},{44,71},{30,44}},Color(105,37,71));
        poly({{36,31+h},{54,46},{43,63},{31,39}},gold);
        poly({{72,31+h},{56,46},{66,63},{78,39}},Color(165,113,54));
        oval(55,54,7,8,ink);
        oval(55,53,4,5,exposed?Color(243,100,62):Color(88,203,183));
        // 苍白面具，细长鼻梁与不对称眼窝。
        oval(54,18+h,23,26,ink);
        oval(52,18+h,19,23,Color(190,186,149));
        poly({{35,10+h},{43,35+h},{56,41+h},{68,28+h},{65,4+h}},Color(223,213,177));
        oval(43,15+h,7,6,ink);oval(60,12+h,6,7,ink);
        oval(42,15+h,2,3,exposed?Color(255,112,66):glint);
        oval(59,12+h,2,3,glint);
        poly({{51,14+h},{43,25+h},{54,26+h}},Color(125,112,91));
        line(43,31+h,59,32+h,ink);
        line(46,34+h,55,35+h,ink);
        // 宽檐戏帽，帽带与金属徽记。
        poly({{26,1+h},{31,-25+h},{63,-29+h},{75,1+h}},ink);
        poly({{31,-2+h},{35,-21+h},{60,-25+h},{69,-2+h}},Color(65,31,65));
        poly({{34,-20+h},{43,-23+h},{40,-3+h},{32,-3+h}},Color(121,54,93));
        poly({{31,-7+h},{67,-10+h},{70,-2+h},{30,2+h}},gold);
        oval(50,1+h,36,6,ink);
        oval(49,-1+h,32,3,Color(113,48,79));
        oval(59,-6+h,5,5,glint);
        // 双臂操纵木架，破防时手臂下垂。
        float handY=exposed?70:29+sway*3;
        poly({{31,35},{19,42},{12,handY+10},{23,handY+13},{39,49}},ink);
        poly({{32,39},{22,45},{17,handY+9},{22,handY+9},{35,49}},Color(148,52,82));
        poly({{75,36},{88,43},{97,handY+9},{86,handY+13},{68,49}},ink);
        poly({{75,40},{85,45},{92,handY+8},{87,handY+9},{72,49}},Color(148,52,82));
        oval(17,handY+7,7,7,Color(195,188,154));
        oval(92,handY+7,7,7,Color(195,188,154));
        if(!exposed)
        {
            poly({{6,handY-1},{98,handY-6},{100,handY+1},{7,handY+6}},ink);
            poly({{9,handY},{95,handY-4},{96,handY-1},{9,handY+3}},gold);
            line(49,handY-13,58,handY+13,ink);
            oval(53,handY,5,5,glint);
        }
    }
    else
    {
        const Color wood(161,103,53), light(211,157,87), dark(99,57,36);
        auto joint=[&](float x,float y,float r)
        {
            oval(x,y,r+2,r+2,ink);oval(x,y,r,r,wood);
            oval(x-1,y-1,r*0.43f,r*0.43f,gold);
        };
        auto limb=[&](float x,float y,float X,float Y,float w)
        {
            float len=std::sqrt((X-x)*(X-x)+(Y-y)*(Y-y));
            float a=(Y-y)*w/std::max(1.0f,len),b=(x-X)*w/std::max(1.0f,len);
            poly({{x+a,y+b},{X+a,Y+b},{X-a,Y-b},{x-a,y-b}},ink);
            line(x,y,X,Y,wood);
            poly({{x+a*.65f,y+b*.65f},{X+a*.65f,Y+b*.65f},{X-a*.65f,Y-b*.65f},{x-a*.65f,y-b*.65f}},wood);
            line(x+a*.45f,y+b*.45f,X+a*.45f,Y+b*.45f,light);
        };
        float step=eating?0:stride*9;
        limb(43,77,34+step,92,8);limb(34+step,92,37+step,105,7);
        limb(68,77,75-step,92,8);limb(75-step,92,72-step,105,7);
        joint(34+step,92,5);joint(75-step,92,5);
        oval(31+step,108,15,6,ink);oval(29+step,106,12,4,dark);
        oval(67-step,108,15,6,ink);oval(65-step,106,12,4,dark);
        // 木偶胸腔及拼接木板。
        poly({{31,37},{76,37},{83,53},{73,81},{37,81},{25,53}},ink);
        poly({{34,40},{73,40},{79,53},{70,77},{40,77},{29,53}},wood);
        poly({{35,42},{49,42},{45,75},{40,75},{31,53}},light);
        line(55,43,55,76,dark);line(32,57,76,57,dark);
        oval(55,61,9,9,ink);oval(55,61,5,5,Color(109,204,186));
        // 独立肩肘腕关节，啃食时双手向前抓取。
        float hx=eating?4:13+sway*5,hy=eating?39+sway*4:73;
        limb(31,44,17,56,8);limb(17,56,hx,hy,7);
        limb(76,44,90,59,8);limb(90,59,87-sway*5,76,7);
        joint(31,44,8);joint(76,44,8);joint(17,56,6);joint(90,59,6);
        oval(hx,hy,8,9,ink);oval(hx,hy,6,7,light);
        oval(87-sway*5,76,8,9,ink);oval(87-sway*5,76,6,7,wood);
        // 木雕头部与可活动下颚。
        float nod=eating?sway*2:0;
        oval(51,13+nod,29,29,ink);
        oval(49,12+nod,25,25,wood);
        poly({{31,-4+nod},{45,-12+nod},{57,-6+nod},{61,26+nod},{37,31+nod},{25,13+nod}},light);
        oval(36,8+nod,8,10,ink);oval(58,7+nod,8,10,ink);
        oval(34,8+nod,3,5,Color(250,208,98));
        oval(56,7+nod,3,5,Color(250,208,98));
        poly({{43,10+nod},{32,19+nod},{47,21+nod}},dark);
        float jaw=eating?5+std::abs(sway)*7:2;
        poly({{29,24+nod},{68,24+nod},{63,34+jaw+nod},{35,34+jaw+nod}},ink);
        poly({{34,28+jaw+nod},{63,28+jaw+nod},{59,34+jaw+nod},{39,34+jaw+nod}},wood);
        for(int i=0;i<5;++i)
            poly({{33.0f+i*6,25+nod},{37.0f+i*6,25+nod},{36.0f+i*6,29+nod}},Color(231,213,164));
        joint(69,25+nod,4);
        // 受损程度直接表现为裂纹，而非只有血条变化。
        if(health<0.75f)
        {
            line(48,-12,43,0,ink);line(43,0,49,5,ink);line(49,5,45,15,ink);
        }
        if(health<0.4f)
        {
            line(73,42,61,49,ink);line(61,49,65,60,ink);line(65,60,53,72,ink);
            line(28,17,39,22,ink);line(39,22,35,30,ink);
        }
        for(float x:{31.0f,76.0f})
        {
            oval(x,36,4,4,ink);oval(x,36,2,2,gold);
        }
    }
}


struct PrototypeStringPoint
{
    float x,y;
};

static PrototypeStringPoint PrototypeAnchor(Reanimation* body,const char* track,float x,float y)
{
    if (!body || !body->TrackExists(track))
        return {x,y};
    SexyTransform2D matrix;
    body->GetTrackMatrix(body->FindTrackIndex(track),matrix);
    if (!std::isfinite(matrix.m02) || !std::isfinite(matrix.m12))
        return {x,y};
    return {matrix.m02,matrix.m12};
}

static void DrawPrototypeString(Graphics& g,PrototypeStringPoint a,PrototypeStringPoint b,float phase)
{
    const float dx=b.x-a.x,dy=b.y-a.y;
    const float length=std::sqrt(dx*dx+dy*dy);
    if(length<1.0f) return;
    const float sag=std::min(10.0f,length*0.045f);
    const float sway=std::sin(phase)*std::min(2.5f,length*0.012f);
    constexpr int segments=16;
    auto point=[&](int i)
    {
        const float u=static_cast<float>(i)/segments;
        const float bend=4.0f*u*(1.0f-u);
        return PrototypeStringPoint{a.x+dx*u+sway*bend,a.y+dy*u+sag*bend};
    };
    for(int pass=0;pass<2;++pass)
    {
        g.SetColor(pass==0?Color(52,38,29,175):Color(205,183,126,205));
        auto prev=point(0);
        for(int i=1;i<=segments;++i)
        {
            auto next=point(i);
            const float offset=pass==0?0.65f:0.0f;
            g.DrawLineAA(prev.x+offset,prev.y+offset,next.x+offset,next.y+offset);
            prev=next;
        }
    }
}

void Zombie::DrawPrototypeBoss(Graphics* g)
{
    const auto* st = PuppeteerSideTable::TryGet(*this);
    if (st && (st->boss == 1 || st->boss == 11))
    {
        const bool puppet = st->boss == 11;
        const bool exposed = !puppet && PrototypeVulnerable();
        if (st->departureReady) return;
        const int t = st->tick;
        Graphics art(*g);
        ZombieDrawPosition pos;
        GetDrawPos(pos);
        const float lift = puppet ? 0.0f :
            PrototypeStageLift(mZombieAge,t,st->window,st->travelTicks);
        // Transit is entirely offscreen; do not draw dangling strings or HUD.
        if (!puppet && GetPrototypeMotion(mZombieAge,t,st->window,st->travelTicks)
            == PrototypeMotion::Transit)
            return;
        if (mFromWave == ZOMBIE_WAVE_PUPPETEER)
        {
            const float visibility = std::clamp(1.0f + lift / 350.0f, 0.0f, 1.0f);
            if (visibility > 0.0f)
            {
                const int rx = puppet ? 24 : 38;
                const int ry = puppet ? 7 : 11;
                for (int layer = 0; layer < 3; ++layer)
                {
                    const int w = rx - layer * 5;
                    const int h = ry - layer * 2;
                    art.SetColor(Color(25, 30, 20, static_cast<int>((35 + layer * 18) * visibility)));
                    for (int y = -h; y <= h; ++y)
                    {
                        const int half = static_cast<int>(w * std::sqrt(std::max(0.0f, 1.0f - float(y*y)/float(h*h))));
                        art.FillRect(static_cast<int>(55 + pos.mImageOffsetX)-half,
                            static_cast<int>(115 + pos.mImageOffsetY + pos.mBodyY)+y,
                            2*half+1, 1);
                    }
                }
            }
        }
        Graphics character(art);
        character.TranslateF(0.0f,lift);
        auto* ownBody = mApp->ReanimationTryToGet(mBodyReanimID);
        const bool hasCustomRig = ownBody && ownBody->TrackExists("anchor_shoulder");
        if (hasCustomRig)
        {
            Color colorOverride, extraAdditiveColor;
            bool enableExtraAdditiveDraw;
            GetBodyDrawColors(colorOverride, extraAdditiveColor, enableExtraAdditiveDraw);
            ownBody->mColorOverride = colorOverride;
            ownBody->mExtraAdditiveColor = extraAdditiveColor;
            ownBody->mEnableExtraAdditiveDraw = enableExtraAdditiveDraw;
            ownBody->DrawRenderGroup(&character,RENDER_GROUP_NORMAL);
        }
        else
            DrawPuppetCharacter(character,puppet,exposed,
                mIsEating,mZombieAge,
                static_cast<float>(mBodyHealth)/std::max(1,mBodyMaxHealth));
        Reanimation* anchorBody = hasCustomRig ? ownBody : nullptr;
        if(!puppet && lift < -1.0f)
        {
            auto shoulder=PrototypeAnchor(anchorBody,"anchor_shoulder",65,35);
            auto head=PrototypeAnchor(anchorBody,"anchor_head",45,10);
            shoulder.y+=lift;
            head.y+=lift;
            DrawPrototypeString(art,{shoulder.x,-420.0f},shoulder,t*0.03f);
            DrawPrototypeString(art,{head.x,-420.0f},head,t*0.03f+1.0f);
        }
        if (puppet)
        {
            auto* parent = mBoard->ZombieTryToGet(st->parent);
            const auto* parentState = parent ? PuppeteerSideTable::TryGet(*parent) : nullptr;
            if (mBodyHealth > 0 && parent && parentState && !parent->mDead &&
                parent->mBodyHealth > 0 && !parent->IsDeadOrDying())
            {
                auto* parentBody = mApp->ReanimationTryToGet(parent->mBodyReanimID);
                Reanimation* parentAnchorBody = (parentBody && parentBody->TrackExists("anchor_controller")) ? parentBody : nullptr;
                auto source=PrototypeAnchor(parentAnchorBody,"anchor_controller",20,45);
                source.x+=parent->mX-mX;
                source.y+=parent->mY-mY+
                    PrototypeStageLift(parent->mZombieAge,parentState->tick,
                        parentState->window,parentState->travelTicks);
                auto shoulder=PrototypeAnchor(anchorBody,"anchor_shoulder",65,40);
                auto wrist=PrototypeAnchor(anchorBody,"anchor_controller",20,65);
                DrawPrototypeString(art,source,shoulder,t*0.025f);
                DrawPrototypeString(art,{source.x-3.0f,source.y+1.0f},wrist,t*0.025f+1.3f);
            }
            if((t>=350 && t<420) || (t>=1510 && t<1580))
            {
                int x=static_cast<int>(st->endX)-mX+40;
                int y=static_cast<int>(st->endY)-mY+75;
                art.SetColor(Color(230,70,45,230));
                art.DrawLineAA(40,75,x,y);
                if(IMAGE_BUNGEETARGET)
                    art.DrawImage(IMAGE_BUNGEETARGET,x-30,y-12,60,24);
            }
        }
        else
        {
            // Wooden control bar and live plant strings.
            const int pullTick=t>1160?t-1160:t;
            if(pullTick>=180 && pullTick<350 && !exposed && st->window==0 && lift>=-1.0f)
            {
                for(int i=0;i<st->pullCount;++i)
                {
                    int f=st->pullFrom[i],d=st->pullTo[i];
                    if(f==d || !st->pullIDs[i]) continue;
                    int x=mBoard->GridToPixelX(f%MAX_GRID_SIZE_X,f/MAX_GRID_SIZE_X)-mX+40;
                    int y=mBoard->GridToPixelY(f%MAX_GRID_SIZE_X,f/MAX_GRID_SIZE_X)-mY+35;
                    int tx=mBoard->GridToPixelX(d%MAX_GRID_SIZE_X,d/MAX_GRID_SIZE_X)-mX+40;
                    int ty=mBoard->GridToPixelY(d%MAX_GRID_SIZE_X,d/MAX_GRID_SIZE_X)-mY+35;
                    art.SetColor(Color(255,220,145,230));
                    float progress=std::clamp((pullTick-240)/90.0f,0.0f,1.0f);
                    progress=progress*progress*(3.0f-2.0f*progress);
                    auto source=PrototypeAnchor(anchorBody,"anchor_controller",45,18);
                    source.y+=lift;
                    PrototypeStringPoint target{x+(tx-x)*progress,y+(ty-y)*progress};
                    if (auto* anchor=mBoard->mPlants.DataArrayTryToGet(st->pullIDs[i]))
                    {
                        if (!anchor->mDead)
                        {
                            target.x=anchor->mX-mX+40.0f;
                            target.y=anchor->mY-mY+35.0f;
                        }
                    }
                    DrawPrototypeString(art,source,target,t*0.025f+i);
                    art.SetColor(Color(255,150,60,230));
                    art.DrawLineAA(x,y,tx,ty);
                    if(IMAGE_BUNGEETARGET)
                        art.DrawImage(IMAGE_BUNGEETARGET,tx-28,ty+20,56,22);
                }
            }
            if (exposed && IMAGE_PROJECTILE_STAR)
                art.DrawImage(IMAGE_PROJECTILE_STAR,35,30,24,24);
        }
        return;
    }
}
