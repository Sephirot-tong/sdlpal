// SDL reports mouse coordinates in window points, even on Retina displays.
static void PAL_ModernMouse(const SDL_Event *e)
{
   extern SDL_Window *gpWindow;
   BOOL motion = e->type == SDL_EVENT_MOUSE_MOTION;
   if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
   {
      if (gpWindow && e->window.windowID == SDL_GetWindowID(gpWindow))
      {
         gesture.active = gesture.dragging = FALSE;
         PAL_CancelWalk();
      }
      return;
   }
   if (!motion && e->type != SDL_EVENT_MOUSE_BUTTON_DOWN && e->type != SDL_EVENT_MOUSE_BUTTON_UP)
      return;
   if (!gpWindow || (motion ? e->motion.windowID : e->button.windowID) != SDL_GetWindowID(gpWindow) ||
       (motion ? e->motion.which : e->button.which) == SDL_TOUCH_MOUSEID)
      return;

   if (!motion && e->button.button == SDL_BUTTON_RIGHT && e->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
   {
      gesture.active = gesture.dragging = FALSE;
      PAL_CancelWalk();
      g_InputState.dwKeyPress |= kKeyMenu;
      return;
   }
   if (motion ? !gesture.active : e->button.button != SDL_BUTTON_LEFT) return;
   if (e->type == SDL_EVENT_MOUSE_BUTTON_UP)
   {
      BOOL held = gesture.dragging;
      gesture.active = gesture.dragging = FALSE;
      if (held) PAL_CancelWalk();
      return;
   }

   int w, h;
   if (!SDL_GetWindowSize(gpWindow, &w, &h) || w <= 0 || h <= 0 ||
       gfTouchXMax <= gfTouchXMin || gfTouchYMax <= gfTouchYMin) return;
   float x = (motion ? e->motion.x : e->button.x) / w;
   float y = (motion ? e->motion.y : e->button.y) / h;
   if (x < gfTouchXMin || x >= gfTouchXMax || y < gfTouchYMin || y >= gfTouchYMax)
   {
      if (motion)
      {
         gesture.active = gesture.dragging = FALSE;
         PAL_CancelWalk();
      }
      return;
   }
   gesture.tx = (int)((x - gfTouchXMin) * 320 / (gfTouchXMax - gfTouchXMin));
   gesture.ty = (int)((y - gfTouchYMin) * 200 / (gfTouchYMax - gfTouchYMin));
   if (motion) return;
   if (gesture.field)
   {
      gesture.active = TRUE;
      gesture.started = SDL_GetTicks();
      PAL_TouchDestination(gesture.tx, gesture.ty);
   }
   else
   {
      gesture.tap = TRUE;
      g_InputState.dwKeyPress |= kKeySearch;
   }
}
