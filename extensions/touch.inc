// Shared pointer input, included from input.c after the viewport bounds.
#if PAL_MODERN_MOUSE
BOOL gModernTouch = TRUE;
#else
BOOL gModernTouch;
#endif
static struct {
   SDL_FingerID first, second;
   BOOL active, pair, dragging, field, beganInField, tap;
   float x, y, stepX, stepY;
   float secondX, secondY, span, midpoint;
   int mapMotion, initialZoom, initialOpacity;
   int tx, ty;
   Uint64 started;
   PALDIRECTION direction;
} gesture;

void PAL_TouchReset(void)
{
   SDL_zero(gesture);
   gesture.direction = kDirUnknown;
   PAL_CancelWalk();
}

void PAL_TouchField(BOOL field)
{
   gesture.field = field;
}

PALDIRECTION PAL_TouchDirection(void)
{
#if PAL_MODERN_MOUSE
   // Re-evaluate the screen target as the viewport follows the party.
   if (gesture.active && SDL_GetTicks() - gesture.started >= 240)
   {
      gesture.dragging = TRUE;
      PAL_TouchDestination(gesture.tx, gesture.ty);
   }
#endif
   return gesture.dragging && gesture.beganInField ? gesture.direction : kDirUnknown;
}

BOOL PAL_TouchHit(int x, int y, int w, int h)
{
   return gesture.tap && (g_InputState.dwKeyPress & kKeySearch) &&
      gesture.tx >= x && gesture.tx < x + w && gesture.ty >= y && gesture.ty < y + h;
}

int PAL_TouchGrid(int current, int count, int columns, int rows, int offset, int x, int y, int width)
{
   if (!gesture.tap) return current;
   int first = SDL_max(0, current / columns - offset) * columns;
   if (PAL_TouchHit(x, y, columns * width, rows * 18))
   {
      int index = first + (gesture.ty - y) / 18 * columns + (gesture.tx - x) / width;
      if (index < count) return index;
   }
   g_InputState.dwKeyPress &= ~kKeySearch;
   return current;
}

#if PAL_MODERN_MOUSE
#include "mouse.inc"
#else
static void PAL_ModernTouch(const SDL_Event *e)
{
   const SDL_TouchFingerEvent *f = &e->tfinger;
   if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_FINGER_CANCELED)
   {
      PAL_TouchReset();
      return;
   }
   if (e->type != SDL_EVENT_FINGER_DOWN && e->type != SDL_EVENT_FINGER_MOTION &&
       e->type != SDL_EVENT_FINGER_UP) return;
   if (gfTouchXMax <= gfTouchXMin || gfTouchYMax <= gfTouchYMin) return;
   float x = (f->x - gfTouchXMin) * 320 / (gfTouchXMax - gfTouchXMin);
   float y = (f->y - gfTouchYMin) * 200 / (gfTouchYMax - gfTouchYMin);
   if (e->type == SDL_EVENT_FINGER_DOWN)
   {
      if (gesture.active)
      {
         if (!gesture.pair && !gesture.dragging && f->fingerID != gesture.first)
         {
            gesture.pair = TRUE;
            gesture.second = f->fingerID;
            gesture.secondX = x;
            gesture.secondY = y;
            gesture.span = hypotf(x - gesture.x, y - gesture.y);
            gesture.midpoint = (gesture.y + y) * 0.5f;
            gesture.initialZoom = gMapAssist.zoom;
            gesture.initialOpacity = gMapAssist.opacity;
         }
         return;
      }
      if (x < 0 || x >= 320 || y < 0 || y >= 200) return;
      gesture.beganInField = gesture.field;
      gesture.active = TRUE;
      gesture.first = f->fingerID;
      gesture.x = gesture.stepX = x;
      gesture.y = gesture.stepY = y;
      gesture.started = SDL_GetTicks();
      return;
   }
   if (!gesture.active) return;
   if (gesture.pair)
   {
      if (f->fingerID != gesture.first && f->fingerID != gesture.second) return;
      if (gesture.beganInField && gMapAssist.visible && e->type == SDL_EVENT_FINGER_MOTION)
      {
         if (f->fingerID == gesture.first) { gesture.x = x; gesture.y = y; }
         else { gesture.secondX = x; gesture.secondY = y; }
         float pinch = hypotf(gesture.x - gesture.secondX, gesture.y - gesture.secondY) - gesture.span;
         float slide = gesture.midpoint - (gesture.y + gesture.secondY) * 0.5f;
         if (!gesture.mapMotion && (fabsf(pinch) >= 14 || fabsf(slide) >= 10))
         {
            gesture.mapMotion = fabsf(pinch) > fabsf(slide) * 1.4f ? 1 : 2;
            PAL_CancelWalk();
         }
         if (gesture.mapMotion == 1)
            gMapAssist.zoom = SDL_clamp(gesture.initialZoom + (int)roundf(pinch/26), 0, 5);
         if (gesture.mapMotion == 2)
            gMapAssist.opacity = SDL_clamp(gesture.initialOpacity + (int)roundf(slide/20), 0, 5);
      }
      if (e->type == SDL_EVENT_FINGER_UP)
      {
         if (!gesture.mapMotion && SDL_GetTicks() - gesture.started < 500) g_InputState.dwKeyPress |= kKeyMenu;
         PAL_TouchReset();
      }
      return;
   }
   if (gesture.first != f->fingerID) return;
   float dx = x - gesture.x, dy = y - gesture.y;
   if (dx * dx + dy * dy > 49)
   {
      gesture.dragging = TRUE;
      PAL_CancelWalk();
      gesture.direction = dx >= 0 ? (dy < 0 ? kDirNorth : kDirEast) : (dy < 0 ? kDirWest : kDirSouth);
   }
   else gesture.direction = kDirUnknown;
   if (e->type == SDL_EVENT_FINGER_MOTION)
   {
      if (!gesture.beganInField && gesture.dragging)
      {
         dx = x - gesture.stepX;
         dy = y - gesture.stepY;
         if (dx * dx + dy * dy >= 196)
         {
            g_InputState.dwKeyPress |= fabsf(dy) >= fabsf(dx) ?
               (dy < 0 ? kKeyUp : kKeyDown) : (dx < 0 ? kKeyLeft : kKeyRight);
            gesture.stepX = x;
            gesture.stepY = y;
         }
      }
      return;
   }
   BOOL tap = !gesture.dragging && gesture.beganInField == gesture.field;
   gesture.active = gesture.dragging = FALSE;
   if (!tap || x < 0 || y < 0 || x >= 320 || y >= 200) return;
   if (gesture.field && y < 27 && (x < 36 || (gMapAssist.visible && x < 280)))
   {
      PAL_CancelWalk();
      if (x < 36) gMapAssist.visible = !gMapAssist.visible;
      else if (x >= 52 && x < 110 && SDL_GetTicks() - gesture.started >= 550)
         gMapAssist.noclip = !gMapAssist.noclip;
      else if (x >= 132 && x < 190) gMapAssist.loot = !gMapAssist.loot;
      else if (x >= 212 && x < 270) gMapAssist.player = !gMapAssist.player;
   }
   else if (gesture.field && x >= 288 && y < 30)
   {
      PAL_CancelWalk();
      g_InputState.dwKeyPress |= kKeyMenu;
   }
   else if (gesture.field && SDL_GetTicks() - gesture.started < 450)
      PAL_TouchDestination((int)x, (int)y);
   else
   {
      gesture.tap = TRUE;
      gesture.tx = (int)x;
      gesture.ty = (int)y;
      g_InputState.dwKeyPress |= kKeySearch;
   }
}
#endif
