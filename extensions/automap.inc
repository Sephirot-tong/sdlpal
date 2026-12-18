// Follow only the short pickup sequence. Never run a trigger to inspect it.
// A chest's 0004 calls the opening animation before the reward.
static BOOL
PAL_IsPickup(const EVENTOBJECT *obj)
{
   int pc = obj->wTriggerScript;
   if (obj->sState <= 0 || obj->sVanishTime > 0 ||
       obj->wTriggerMode < kTriggerSearchNear || obj->wTriggerMode > kTriggerSearchFar ||
       obj->nSpriteFrames == 3)
      return FALSE;

   for (int step = 0; step < 16 && pc > 0 && pc < gpGlobals->g.nScriptEntry; step++)
   {
      const SCRIPTENTRY *s = &gpGlobals->g.lprgScriptEntry[pc++];
      switch (s->wOperation)
      {
      case 0x0003:
         if (s->rgwOperand[1]) return FALSE;
         pc = s->rgwOperand[0];
         break;
      case 0x0004: case 0x0005: case 0x003e: case 0x0047:
      case 0x0049: case 0xffff:
         break;
      case 0x001e:
         return (SHORT)s->rgwOperand[0] > 0;
      case 0x001f:
         return s->rgwOperand[0] > 0 && s->rgwOperand[0] < MAX_OBJECTS &&
                (SHORT)s->rgwOperand[1] >= 0;
      default:
         return FALSE;
      }
   }
   return FALSE;
}

// Scene-only RGBA overlay. Keep the indexed game surface intact for menus,
// transitions and saves. Re-presenting a frame must retain its overlay.
static SDL_Surface *s_mapFrame;
static BOOL s_mapReady, s_mapVisible;
PALMAPASSIST gMapAssist = { FALSE, 0, 4, FALSE, FALSE, FALSE };
static BYTE s_mapEdges[256][64];
static int s_mapNumber = -1;
static int s_left, s_top, s_right, s_bottom;

void
PAL_CommitAutomap(void)
{
   s_mapVisible = s_mapReady;
   s_mapReady = FALSE;
}

SDL_Surface *
PAL_AutomapFrame(void)
{
   return s_mapVisible && gMapAssist.visible && !gpGlobals->fInBattle ? s_mapFrame : NULL;
}

void
PAL_FreeAutomap(void)
{
   if (s_mapFrame) SDL_DestroySurface(s_mapFrame);
   s_mapFrame = NULL;
   s_mapVisible = FALSE;
   s_mapReady = FALSE;
   s_mapNumber = -1;
}

// Rows alternate between the two half-tiles. Each bit represents the edge
// shared by a walkable diamond and a blocked neighbour, clockwise from NE.
static void
PAL_CacheMapEdges(LPCPALMAP map)
{
   SDL_zero(s_mapEdges);
   s_left = s_top = 2048;
   s_right = s_bottom = 0;
   for (int row = 0; row < 256; row++)
   {
      for (int x = 0; x < 64; x++)
      {
         if (PAL_MapTileIsBlocked(x, row / 2, row & 1, map)) continue;
         for (int d = 0; d < 4; d++)
         {
            int nx = x + (row & 1) - (d >= 2);
            int ny = row + ((d == 1 || d == 2) ? 1 : -1);
            if (nx >= 0 && nx < 64 && ny >= 0 && ny < 256 &&
                PAL_MapTileIsBlocked(nx, ny / 2, ny & 1, map))
               s_mapEdges[row][x] |= 1 << d;
         }
         if (s_mapEdges[row][x])
         {
            int wx = 32 * x + 16 * (row & 1), wy = row * 8;
            s_left = min(s_left, wx - 16);
            s_right = max(s_right, wx + 16);
            s_top = min(s_top, wy - 8);
            s_bottom = max(s_bottom, wy + 8);
         }
      }
   }
   if (s_left > s_right)
   {
      s_left = s_top = 0;
      s_right = s_bottom = 2048;
   }
   s_mapNumber = map->iMapNum;
}

static BOOL
PAL_MapExit(const EVENTOBJECT *obj)
{
   if (obj->wTriggerMode < kTriggerTouchNear) return FALSE;
   int pc = obj->wTriggerScript;
   for (int i = 0; i < 12 && pc > 0 && pc < gpGlobals->g.nScriptEntry; i++)
   {
      const SCRIPTENTRY *s = &gpGlobals->g.lprgScriptEntry[pc++];
      if (s->wOperation == 0x0059)
         return s->rgwOperand[0] > 0 && s->rgwOperand[0] != gpGlobals->wNumScene;
      if (s->wOperation == 3 && !s->rgwOperand[1]) pc = s->rgwOperand[0];
      else if (s->wOperation < 4) break;
   }
   return FALSE;
}

static void
PAL_MapBox(int x, int y, int w, int h, Uint32 color)
{
   SDL_Rect rect = {x, y, w, h};
   SDL_FillSurfaceRect(s_mapFrame, &rect, color);
}

static void
PAL_BuildAutomap(LPCPALMAP map, int scene, int playerX, int playerY)
{
   // Two samples per logical pixel. A tile spans 2*step by step samples.
   static const int extra[] = {0, 2, 4, 8, 12, 20};
   int w = 640, h = 400;
   if (s_mapFrame && (s_mapFrame->w != w || s_mapFrame->h != h)) PAL_FreeAutomap();
   if (!s_mapFrame) s_mapFrame = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_RGBA32);
   if (!s_mapFrame) return;
   SDL_FillSurfaceRect(s_mapFrame, NULL, 0);
   if (s_mapNumber != map->iMapNum) PAL_CacheMapEdges(map);

   // Fit the actual maze, excluding blank margins in the 2048x2048 map.
   int fit = min((w - 20) * 16 / (s_right - s_left), (h - 20) * 16 / (s_bottom - s_top));
   int step = SDL_clamp(fit, 2, 8) + extra[gMapAssist.zoom];
   int cx = playerX * step / 16, cy = playerY * step / 16;
   int ox = w / 2 - (s_left + s_right) * step / 32;
   int oy = h / 2 - (s_top + s_bottom) * step / 32;
   if (gMapAssist.zoom || cx + ox < 8 || cx + ox >= w - 8) ox = w / 2 - cx;
   if (gMapAssist.zoom || cy + oy < 8 || cy + oy >= h - 8) oy = h / 2 - cy;
   static const BYTE opacity[] = {24, 55, 105, 155, 205, 255};
   int alpha = opacity[gMapAssist.opacity];
   Uint32 wall = SDL_MapSurfaceRGBA(s_mapFrame, 219, 234, 244, alpha);
   Uint32 shade = SDL_MapSurfaceRGBA(s_mapFrame, 6, 14, 24, alpha * 3 / 4);
   for (int row = 0; row < 256; row++)
   {
      int y = oy + row * step / 2;
      if (y < -step || y >= h + step) continue;
      for (int col = 0; col < 64; col++)
      {
         int edges = s_mapEdges[row][col];
         if (!edges) continue;
         int x = ox + (2 * col + (row & 1)) * step;
         if (x < -step || x >= w + step) continue;
         for (int d = 0; d < 4; d++)
         {
            if (!(edges & (1 << d))) continue;
            int dy = (d == 1 || d == 2) ? 1 : -1;
            for (int k = 0; k < step; k++)
            {
               int xx = x + (d < 2 ? k : -k - 1);
               int yy = oy + (row * step + dy * (step - k)) / 2;
               if ((unsigned)xx >= (unsigned)w || yy < 1 || yy + 2 >= h) continue;
               Uint32 *p = (Uint32 *)((BYTE *)s_mapFrame->pixels + yy * s_mapFrame->pitch) + xx;
               int stride = s_mapFrame->pitch / 4;
               p[-stride] = p[0] = wall;
               if (!p[stride]) p[stride] = shade;
            }
         }
      }
   }

   Uint32 gold = SDL_MapSurfaceRGBA(s_mapFrame, 255, 204, 65, 255);
   Uint32 aqua = SDL_MapSurfaceRGBA(s_mapFrame, 73, 255, 234, 255);
   Uint32 green = SDL_MapSurfaceRGBA(s_mapFrame, 102, 255, 127, 255);
   Uint32 blue = SDL_MapSurfaceRGBA(s_mapFrame, 85, 171, 255, 255);
   Uint32 red = SDL_MapSurfaceRGBA(s_mapFrame, 255, 67, 58, 255);
   int end = min(gpGlobals->g.rgScene[scene].wEventObjectIndex, gpGlobals->g.nEventObject);
   for (int i = gpGlobals->g.rgScene[scene - 1].wEventObjectIndex; i < end; i++)
   {
      const EVENTOBJECT *obj = &gpGlobals->g.lprgEventObject[i];
      if (obj->sState <= 0 || obj->sVanishTime > 0) continue;
      int x = ox + (SHORT)obj->x * step / 16, y = oy + (SHORT)obj->y * step / 16;
      if (x < -6 || x > w + 6 || y < -6 || y > h + 6) continue;
      if (PAL_MapExit(obj))
      {
         PAL_MapBox(x - 5, y - 5, 10, 10, green);
         PAL_MapBox(x - 3, y - 3, 6, 6, shade);
      }
      else if (gMapAssist.loot && PAL_IsPickup(obj))
      {
         for (int j = -3; j <= 3; j++)
         {
            int r = 4 - abs(j);
            PAL_MapBox(x - r - 1, y + j, 2 * r + 2, 1, shade);
            PAL_MapBox(x - r, y + j, 2 * r, 1, obj->wSpriteNum ? gold : aqua);
         }
      }
      else if (obj->wSpriteNum && obj->nSpriteFrames == 3 &&
               obj->wTriggerMode >= kTriggerSearchNear && obj->wTriggerMode <= kTriggerSearchFar)
      {
         PAL_MapBox(x - 3, y - 3, 6, 6, shade);
         PAL_MapBox(x - 2, y - 2, 4, 4, blue);
      }
   }
   int x = ox + cx, y = oy + cy;
   int r = gMapAssist.player ? 10 : 6;
   PAL_MapBox(x - r - 1, y - 3, 2 * r + 2, 6, shade);
   PAL_MapBox(x - 3, y - r - 1, 6, 2 * r + 2, shade);
   PAL_MapBox(x - r, y - 1, 2 * r, 3, red);
   PAL_MapBox(x - 1, y - r, 3, 2 * r, red);
   s_mapReady = TRUE;
}

static void
PAL_MapMark(int x, int y, int w, int h, BYTE color)
{
   SDL_Rect r = {x, y, w, h};
   VIDEO_FillRect(gpScreen, &r, color);
}

// Draw on the ground before the sprites so chests and actors occlude the far edge.
static void
PAL_DrawPickupFrames(void)
{
   int scene = gpGlobals->wNumScene;
   if (!gMapAssist.loot || gpGlobals->fInBattle || !scene || scene >= MAX_SCENES) return;

   int end = min(gpGlobals->g.rgScene[scene].wEventObjectIndex, gpGlobals->g.nEventObject);
   int light = (int)(4.5 - 4.0 * SDL_cos((SDL_GetTicks() % 2200) * (2.0 * SDL_PI_D / 2200.0)));
   for (int i = gpGlobals->g.rgScene[scene - 1].wEventObjectIndex; i < end; i++)
   {
      const EVENTOBJECT *obj = &gpGlobals->g.lprgEventObject[i];
      int x = (SHORT)obj->x - PAL_X(gpGlobals->viewport);
      int y = (SHORT)obj->y - PAL_Y(gpGlobals->viewport) + obj->sLayer * 8;
      if (x < -16 || x >= 320 + 16 ||
          y < -9 || y >= 200 + 9 || !PAL_IsPickup(obj))
         continue;

      BYTE color = (obj->wSpriteNum ? 0x27 : 0x87) + light;
      for (int j = -8; j <= 8; j++)
      {
         int dx = 2 * (8 - abs(j));
         PAL_MapMark(x - dx - 1, y + j + 1, 2, 1, 0x01);
         PAL_MapMark(x + dx - 1, y + j + 1, 2, 1, 0x01);
         PAL_MapMark(x - dx - 1, y + j, 2, 1, color);
         PAL_MapMark(x + dx - 1, y + j, 2, 1, color);
      }
   }
}

BOOL PAL_PartyBlocked(int x, int y)
{
   if (!gMapAssist.noclip)
      return PAL_CheckObstacleWithRange(PAL_XY(x, y), TRUE, 0, TRUE);
   int bx = PAL_X(gpGlobals->partyoffset) / 32;
   int by = PAL_Y(gpGlobals->partyoffset) / 16;
   return x < 0 || y < 0 || x / 32 < bx || x / 32 >= 63 - bx ||
      y / 16 < by || y / 16 >= 127 - by;
}

static void
PAL_DrawSceneAssist(void)
{
   if (!gMapAssist.visible && !gMapAssist.player && !gMapAssist.noclip) return;
   int scene = gpGlobals->wNumScene;
   if (gpGlobals->fInBattle || !scene || scene >= MAX_SCENES || !PAL_GetCurrentMap())
      return;
   int px = gpGlobals->rgParty[0].x, py = gpGlobals->rgParty[0].y;
#if PAL_MODERN_TOUCH && !PAL_MODERN_MOUSE
   if (gModernTouch && gMapAssist.visible)
   {
      PAL_DrawText(L"MAP", PAL_XY(4, 4), 0x1c, TRUE, FALSE, FALSE);
      PAL_DrawText(L"PASS", PAL_XY(64, 4), gMapAssist.noclip ? 0x2d : 0x1a, TRUE, FALSE, FALSE);
      PAL_DrawText(L"LOOT", PAL_XY(144, 4), gMapAssist.loot ? 0x2d : 0x1a, TRUE, FALSE, FALSE);
      PAL_DrawText(L"HERO", PAL_XY(224, 4), gMapAssist.player ? 0x2d : 0x1a, TRUE, FALSE, FALSE);
   }
   else
#endif
   if (gMapAssist.noclip)
      PAL_DrawText(L"F2 NOCLIP", PAL_XY(4, 4), 0x2d, TRUE, FALSE, FALSE);
   if (gMapAssist.visible)
      PAL_BuildAutomap(PAL_GetCurrentMap(), scene,
         PAL_X(gpGlobals->viewport) + px, PAL_Y(gpGlobals->viewport) + py);
   if (gMapAssist.player)
   {
      int y = py + gpGlobals->wLayer;
      for (int k = 0; k < 6; k++)
      {
         PAL_MapMark(px - 6 + k, y - 49 + k, 13 - 2 * k, 1, 0);
         PAL_MapMark(px - 5 + k, y - 49 + k, 11 - 2 * k, 1, 0x1c);
      }
      PAL_MapMark(px - 10, y + 8, 21, 2, 0x1c);
   }
}
