#ifndef MAC_MENU_H
#define MAC_MENU_H

using GuiVisibilityToggleCallback = void (*)();

void installGuiVisibilityMenu(GuiVisibilityToggleCallback callback, bool gui_visible);
void updateGuiVisibilityMenu(bool gui_visible);

#endif
