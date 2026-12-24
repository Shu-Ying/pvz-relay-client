bool Zombie::PrototypeVulnerable() const
{
    if (mPrototypeBoss == 1)
        return mPrototypeWindow > 0;
    return mPrototypeBoss == 11;
}

void Zombie::UpdatePrototypeBoss()
{
    if (mApp->mGameScene != SCENE_PLAYING)
        return;
    ++mPrototypeTick;
    const int t = mPrototypeTick;
    const int role = mPrototypeBoss;
    auto place = [](Zombie* z, int col)
    {
        z->mPosX = static_cast<float>(z->mBoard->GridToPixelX(col, z->mRow));
        z->mX = static_cast<int>(z->mPosX);
    };
    auto spawn = [&](int kind, int col, int hp)
    {
        if (!mBoard->mZombies.HasCapacity())
            return;
        const auto type = ZOMBIE_NORMAL;
        Zombie::PreloadZombieResources(type);
        auto* z = mBoard->AddZombieInRow(type, mRow, ZOMBIE_WAVE_DEBUG);
        if (!z) return;
        z->mPrototypeBoss = kind;
        z->mPrototypeParent = mBoard->ZombieGetID(this);
        if (hp > 0)
            z->mBodyHealth = z->mBodyMaxHealth = hp;
        place(z, col);
    };
    if (role == 1 || role == 11)
    {
        ++mZombieAge;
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
        z->mPrototypeStartX=z->mPosX;
        z->mPrototypeStartY=z->mPosY;
        z->mPrototypeEndX=mBoard->GridToPixelX(c,r);
        z->mPrototypeEndY=mBoard->GetPosYBasedOnRow(z->mPrototypeEndX,r);
    };
    auto travel = [&](Zombie* z,float f)
    {
        f=std::clamp(f,0.0f,1.0f);
        z->mPosX=z->mPrototypeStartX+(z->mPrototypeEndX-z->mPrototypeStartX)*f;
        z->mPosY=z->mPrototypeStartY+(z->mPrototypeEndY-z->mPrototypeStartY)*f;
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
        auto* parent=mBoard->ZombieTryToGet(mPrototypeParent);
        if(!parent || parent->mDead || parent->mPrototypeWindow>0)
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
            mPrototypeLastCell=-1;
        }
        if(active<2320 && roundTick==320)
        {
            mPrototypeTravelTicks=0;
            StartWalkAnim(12);
        }
        if(active<2320 && roundTick>=320 && roundTick<1040)
        {
            {
                Plant* prey=FindPlantTarget(ATTACKTYPE_CHEW);
                if(prey && !mMindControlled)
                {
                    StartEating();
                    UpdateAnimSpeed();
                    SetAnimRate(18.0f);
                    if(mZombieAge%(TICKS_BETWEEN_EATS*2)==0)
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
                    if(!IsImmobilizied())
                    {
                        const float dx=mPrototypeEndX-mPrototypeStartX;
                        const float dy=mPrototypeEndY-mPrototypeStartY;
                        const float distance=std::sqrt(dx*dx+dy*dy);
                        const float duration=std::max(1.0f,distance/0.85f);
                        travel(this,++mPrototypeTravelTicks/duration);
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
            mPrototypeStartX=mPosX;
            mPrototypeStartY=mPosY;
            mPrototypeEndX=parent->mPosX;
            mPrototypeEndY=parent->mPosY;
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
        if(mPrototypeWindow>0)
        {
            if(mPrototypeWindow==800)
                SetAnimRate(0.0f);
            if(mPrototypeWindow!=800)
            {
                if(t==201) StartWalkAnim(12);
                if(t>200 && t<=200+mPrototypeTravelTicks)
                {
                    float f=(t-200)/static_cast<float>(mPrototypeTravelTicks);
                    travel(this,f*f*(3.0f-2.0f*f));
                }
                else
                    SetAnimRate(0.0f);
            }
            if(t>=mPrototypeWindow)
            {
                mPrototypeWindow=0;
                mPrototypeTick=0;
                ++mPrototypeSkill;
                StartWalkAnim(12);
            }
            return;
        }
        if(t==1)
            spawn(11,std::max(0,mBoard->PixelToGridXKeepOnBoard(mX+40,mY+40)-2),2700);
        Zombie* puppet=nullptr;
        for(Zombie* z:mBoard->mZombies)
            if(z->mPrototypeBoss==11 && !z->mDead && !z->IsDeadOrDying() &&
               z->mPrototypeParent==mBoard->ZombieGetID(this)) puppet=z;
        if(t==1 && puppet) puppet->mBodyHealth=std::clamp(mPrototypePuppetHP,1,2700);
        if(!puppet)
        {
            mPrototypePuppetHP=2700;
            mPrototypeWindow=800;
            mPrototypeTick=0;
            mPrototypePullCount=0;
            return;
        }
        const int pullTick=t>1160?t-1160:t;
        if(pullTick==180 && Rand(100)<35)
        {
            mPrototypePullCount=0;
            const int wanted=2+Rand(2);
            const int dirs[3][2]={{1,0},{1,1},{1,-1}};
            const int bossCol=mBoard->PixelToGridXKeepOnBoard(mX+40,mY+40);
            for(Plant* p:mBoard->mPlants)
            {
                if(mPrototypePullCount>=wanted) break;
                if(p->mDead || p->mPlantCol>=7 || p->mSeedType==SEED_COBCANNON) continue;
                PlantsOnLawn stack{};
                mBoard->GetPlantsOnLawn(p->mPlantCol,p->mRow,&stack);
                if(stack.mNormalPlant &&
                   stack.mNormalPlant->mSeedType==SEED_COBCANNON)
                    continue;
                int from=p->mRow*MAX_GRID_SIZE_X+p->mPlantCol;
                bool used=false;
                for(int i=0;i<mPrototypePullCount;++i)
                    if(mPrototypePullFrom[i]==from || mPrototypePullTo[i]==from) used=true;
                if(used) continue;
                for(int k=0;k<3;++k)
                {
                    int j=(k+mPrototypeSkill)%3;
                    int c=p->mPlantCol+dirs[j][0],r=p->mRow+dirs[j][1];
                    if(c>bossCol || std::abs(r-mRow)>std::abs(p->mRow-mRow))
                        continue;
                    if(c<0 || c>=MAX_GRID_SIZE_X || r<0 || r>=MAX_GRID_SIZE_Y ||
                       !mBoard->RowCanHaveZombieType(r,ZOMBIE_NORMAL)) continue;
                    int to=r*MAX_GRID_SIZE_X+c;
                    bool occupied=false;
                    for(Plant* q:mBoard->mPlants)
                        if(!q->mDead && q->mRow==r && q->mPlantCol==c) occupied=true;
                    for(int i=0;i<mPrototypePullCount;++i)
                        if(mPrototypePullTo[i]==to || mPrototypePullFrom[i]==to) occupied=true;
                    if(occupied || !mBoard->MoveSuperGloveStack(p,c,r,true,true)) continue;
                    int i=mPrototypePullCount++;
                    mPrototypePullIDs[i]=mBoard->mPlants.DataArrayGetID(p);
                    mPrototypePullFrom[i]=from;
                    mPrototypePullTo[i]=to;
                    break;
                }
            }
        }
        if(pullTick==240)
        {
            for(int i=0;i<mPrototypePullCount;++i)
            {
                int from=mPrototypePullFrom[i],to=mPrototypePullTo[i];
                Plant* p=mBoard->mPlants.DataArrayTryToGet(mPrototypePullIDs[i]);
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
                    mPrototypePullIDs[i]=0;
                    mPrototypePullTo[i]=from;
                }
            }
        }
        if(pullTick==330) mPrototypePullCount=0;
        if(puppet->mPrototypeTick>=2540)
        {
            mPrototypePuppetHP=std::clamp(puppet->mBodyHealth,1,2700);
            puppet->DieNoLoot();
            mPrototypeTick=0;
            mPrototypePullCount=0;
            int rows[MAX_GRID_SIZE_Y];
            int count=0;
            for(int r=0;r<MAX_GRID_SIZE_Y;++r)
                if(r!=mRow && std::abs(r-mRow)<=3 &&
                   mBoard->RowCanHaveZombieType(r,ZOMBIE_NORMAL))
                    rows[count++]=r;
            const int row=count>0?rows[Rand(count)]:mRow;
            const int col=5+Rand(4);
            destination(this,col,row);
            const float dx=mPrototypeEndX-mPrototypeStartX;
            const float dy=mPrototypeEndY-mPrototypeStartY;
            mPrototypeTravelTicks=std::max(250,
                static_cast<int>(std::ceil(std::sqrt(dx*dx+dy*dy)/0.48f)));
            if(mPrototypeTravelTicks==400)
                ++mPrototypeTravelTicks;
            mPrototypeWindow=400+mPrototypeTravelTicks;
        }
        return;
    }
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

void Zombie::DrawPrototypeBoss(Graphics* g)
{

    if (mPrototypeBoss == 1 || mPrototypeBoss == 11)
    {
        const bool puppet = mPrototypeBoss == 11;
        const bool exposed = !puppet && PrototypeVulnerable();
        const int t = mPrototypeTick;
        Graphics art(*g);
        ZombieDrawPosition pos;
        GetDrawPos(pos);
        // Reuse the actual zombie character rather than a placeholder block.
        if (mBodyReanimID != REANIMATIONID_NULL)
            DrawPuppetCharacter(art, mPrototypeBoss == 11, PrototypeVulnerable(),
            mIsEating, mPrototypeTick,
            static_cast<float>(mBodyHealth) / std::max(1,mBodyMaxHealth));

        const int cx = 45;
        const int cy = 25;
        if (puppet)
        {
            auto* parent = mBoard->ZombieTryToGet(mPrototypeParent);
            if (parent)
            {
                int px = parent->mX-mX+45;
                int py = parent->mY-mY+12;
                art.SetColor(Color(65,34,27,230));
                for (int i=0;i<3;++i)
                    art.DrawLineAA(px+i*9-9,py,cx+i*17-17,cy+15+i*15);
                art.SetColor(Color(250,216,135,220));
                for (int i=0;i<3;++i)
                    art.DrawLineAA(px+i*9-8,py,cx+i*17-16,cy+15+i*15);
            }
            if((t>=350 && t<420) || (t>=1510 && t<1580))
            {
                int x=static_cast<int>(mPrototypeEndX)-mX+40;
                int y=static_cast<int>(mPrototypeEndY)-mY+75;
                art.SetColor(Color(230,70,45,230));
                art.DrawLineAA(40,75,x,y);
                if(IMAGE_BUNGEETARGET)
                    art.DrawImage(IMAGE_BUNGEETARGET,x-30,y-12,60,24);
            }
        }
        else
        {
            // Wooden control bar, theatrical spotlight, and live plant strings.
            if (IMAGE_SPOTLIGHT2 && !exposed)
                art.DrawImage(IMAGE_SPOTLIGHT2,0,65,90,38);
            const int pullTick=t>1160?t-1160:t;
            if(pullTick>=180 && pullTick<330 && !exposed)
            {
                for(int i=0;i<mPrototypePullCount;++i)
                {
                    int f=mPrototypePullFrom[i],d=mPrototypePullTo[i];
                    int x=mBoard->GridToPixelX(f%MAX_GRID_SIZE_X,f/MAX_GRID_SIZE_X)-mX+40;
                    int y=mBoard->GridToPixelY(f%MAX_GRID_SIZE_X,f/MAX_GRID_SIZE_X)-mY+35;
                    int tx=mBoard->GridToPixelX(d%MAX_GRID_SIZE_X,d/MAX_GRID_SIZE_X)-mX+40;
                    int ty=mBoard->GridToPixelY(d%MAX_GRID_SIZE_X,d/MAX_GRID_SIZE_X)-mY+35;
                    art.SetColor(Color(255,220,145,230));
                    float progress=std::clamp((pullTick-240)/90.0f,0.0f,1.0f);
                    progress=progress*progress*(3.0f-2.0f*progress);
                    art.DrawLineAA(45,18,x+(tx-x)*progress,y+(ty-y)*progress);
                    art.SetColor(Color(255,150,60,230));
                    art.DrawLineAA(x,y,tx,ty);
                    if(IMAGE_BUNGEETARGET)
                        art.DrawImage(IMAGE_BUNGEETARGET,tx-28,ty+20,56,22);
                }
            }
            if (exposed && IMAGE_PROJECTILE_STAR)
                art.DrawImage(IMAGE_PROJECTILE_STAR,35,30,24,24);
        }
        art.SetColor(Color(35,20,20,235));
        art.FillRect(12,-36,76,7);
        art.SetColor(exposed || puppet ? Color(245,175,65) : Color(130,180,240));
        art.FillRect(13,-35,std::clamp(74*mBodyHealth/std::max(1,mBodyMaxHealth),0,74),5);
        if (!puppet && mPrototypeWindow==800)
        {
            art.SetColor(Color(35,20,35,255));
            art.FillRect(8,-7,76,8);
            art.SetColor(Color(190,115,245));
            art.FillRect(9,-6,std::clamp(74*(800-t)/800,0,74),6);
            art.SetColor(Color(235,205,255));
            art.DrawRect(8,-7,75,7);
        }
        if (!puppet && !exposed)
        {
            art.SetColor(Color(65,130,220,210));
            art.DrawRect(11,-37,78,9);
        }
        return;
    }
}
