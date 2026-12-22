// A mouse pointer for the pages with lists and questions (RE_ENHANCEMENTS, not original code).
#pragma once
#include "gsys/base.h"

#ifdef RE_ENHANCEMENTS
// What the pointer is over; -1: none of them. Places are in the 640 x 480 layout, from its middle.
s32 pointer_Text(u32 firstLine, u32 count);             // single texts of the page, one after the other
s32 pointer_Row(u32 line, u32 rows, f32 left, f32 right);   // the rows of a list that is one text
int pointer_In(f32 left, f32 top, f32 right, f32 bottom);

// The page can be used with the pointer: call it every time before the buttons are looked at. Takes over "over" as the chosen
// item if the pointer has moved or the button was pressed there. A click beside all items does nothing. 1: another item now.
int pointer_Choose(s32 over, u32* item);
int pointer_Slider(f32 x, f32 y, u8* value);            // an open slider at this place; 1: the pointer is setting it
int pointer_Clicked(void);
void pointer_Press(u32 button);                         // instead of the click

// For the pause menu, which is laid out in pixels and does not use Input_Poll.
int pointer_Ask(void);                                  // wants the pointer; 1: it has moved since the last time
int pointer_Pixels(f32* x, f32* y);                     // from the middle of the picture; 0: not over it

int pointer_Active(void);
void pointer_Poll(u32 held, u32* pressed);              // Input_Poll: shows or hides it, and repeats up and down
#endif
