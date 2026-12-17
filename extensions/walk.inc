// Search the same diagonal grid and interaction range used by keyboard movement.
static struct { int scene, x, y, object; } walk;
static int touchedObject = -1;

void PAL_CancelWalk(void)
{
   walk.scene = 0;
}

void PAL_TouchDestination(int x, int y)
{
   if (!gpGlobals || gpGlobals->fInBattle || gpGlobals->fEnteringScene ||
       !gpGlobals->wNumScene || gpGlobals->wNumScene >= MAX_SCENES) return;
   int scene = gpGlobals->wNumScene;
   walk.scene = scene;
   walk.x = PAL_X(gpGlobals->viewport) + x;
   walk.y = PAL_Y(gpGlobals->viewport) + y;
   walk.object = -1;
   int best = 10000;
   for (int i = gpGlobals->g.rgScene[scene-1].wEventObjectIndex;
        i < gpGlobals->g.rgScene[scene].wEventObjectIndex && i < gpGlobals->g.nEventObject; i++)
   {
      LPEVENTOBJECT p = &gpGlobals->g.lprgEventObject[i];
      if (p->sState <= 0 || p->sVanishTime > 0 || !p->wTriggerScript ||
          !p->wTriggerMode || p->wTriggerMode >= kTriggerTouchNear) continue;
      LPCSPRITE sprite = PAL_GetEventObjectSprite(i + 1);
      int frame = p->wCurrentFrameNum;
      if (p->nSpriteFrames == 3 && (frame == 2 || frame == 3)) frame = frame == 2 ? 0 : 2;
      LPCBITMAPRLE image = sprite ? PAL_SpriteGetFrame(sprite, p->wDirection * p->nSpriteFrames + frame) : NULL;
      int half = image ? SDL_max(9, PAL_RLEGetWidth(image)/2) : 9;
      int height = image ? PAL_RLEGetHeight(image) : 16;
      int dx = abs(walk.x - p->x), dy = p->y + 9 - walk.y;
      int score = dx + abs(dy - height/2);
      if (dx <= half && dy >= 0 && dy <= height && score < best)
      {
         best = score;
         walk.object = i;
      }
   }
}

static int PAL_TouchFacing(int x, int y, LPEVENTOBJECT p)
{
   if (abs(p->x - x) > 112 || abs(p->y - y) > 64) return -1;
   for (int d = 0; d < 4; d++)
   {
      TRIGGERRANGE r = PAL_SearchRangeAt(x, y, d);
      for (int i = 0; i < 13 && i < p->wTriggerMode * 6 - 4; i++)
         if (PAL_MatchesSearch(p, r.rgPos[i], i)) return d;
   }
   return -1;
}

static PALDIRECTION PAL_WalkStep(void)
{
   PALDIRECTION drag = PAL_TouchDirection();
   if (g_InputState.dir != kDirUnknown || g_InputState.dwKeyPress ||
       walk.scene != gpGlobals->wNumScene || gpGlobals->fEnteringScene)
      PAL_CancelWalk();
   if (g_InputState.dir != kDirUnknown) return g_InputState.dir;
   if (drag != kDirUnknown) return drag;
   if (!walk.scene) return kDirUnknown;

   int x = PAL_X(gpGlobals->viewport) + PAL_X(gpGlobals->partyoffset);
   int y = PAL_Y(gpGlobals->viewport) + PAL_Y(gpGlobals->partyoffset);
   LPEVENTOBJECT target = NULL;
   if (walk.object >= 0)
   {
      target = &gpGlobals->g.lprgEventObject[walk.object];
      if (target->sState <= 0 || target->sVanishTime > 0 || !target->wTriggerScript ||
          !target->wTriggerMode || target->wTriggerMode >= kTriggerTouchNear)
      {
         PAL_CancelWalk();
         return kDirUnknown;
      }
      walk.x = target->x;
      walk.y = target->y;
   }
   // Bounded breadth-first search. Replan each step so moving NPCs can block a path.
   enum { R = 22, N = 2 * R + 1 };
   static const int dx[] = {-1,-1,1,1}, dy[] = {1,-1,-1,1};
   struct Node { int u,v,first; } queue[N*N];
   BYTE seen[N][N] = {{0}};
   int head = 0, tail = 1, best = abs(x-walk.x) + 2*abs(y-walk.y);
   int next = kDirUnknown;
   queue[0] = (struct Node){0,0,kDirUnknown};
   seen[R][R] = 1;
   while (head < tail)
   {
      struct Node n = queue[head++];
      int px = x + n.u*16, py = y + n.v*8;
      int distance = abs(px-walk.x) + 2*abs(py-walk.y);
      if (target)
      {
         int facing = PAL_TouchFacing(px, py, target);
         if (facing >= 0)
         {
            if (n.first != kDirUnknown) return n.first;
            gpGlobals->wPartyDirection = facing;
            touchedObject = walk.object;
            g_InputState.dwKeyPress |= kKeySearch;
            PAL_CancelWalk();
            return kDirUnknown;
         }
      }
      if (distance < best) { best = distance; next = n.first; }
      if (!target && distance <= 16) { next = n.first; break; }
      for (int d = 0; d < 4; d++)
      {
         int u = n.u + dx[d], v = n.v + dy[d];
         if (abs(u)>R || abs(v)>R || seen[u+R][v+R]) continue;
         seen[u+R][v+R] = 1;
         int tx = x + u*16, ty = y + v*8;
         if (tx < 0 || tx >= 2048 || ty < 0 || ty >= 2048 ||
             PAL_PartyBlocked(tx, ty)) continue;
         queue[tail++] = (struct Node){u,v,n.first == kDirUnknown ? d : n.first};
      }
   }
   if (next == kDirUnknown) PAL_CancelWalk();
   return next;
}
