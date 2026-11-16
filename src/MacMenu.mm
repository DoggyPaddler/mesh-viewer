#import <Cocoa/Cocoa.h>
#include "MacMenu.h"

@interface GuiVisibilityMenuTarget : NSObject {
@public
    GuiVisibilityToggleCallback callback;
    NSMenuItem *toggleItem;
}
- (void)toggleGui:(id)sender;
@end

@implementation GuiVisibilityMenuTarget
- (void)toggleGui:(id)sender {
    (void)sender;
    if (callback) callback();
}
@end

static GuiVisibilityMenuTarget *guiMenuTarget = nil;

static void setMenuTitle(bool gui_visible) {
    if (guiMenuTarget && guiMenuTarget->toggleItem) {
        [guiMenuTarget->toggleItem setTitle:(gui_visible ? @"Hide GUI" : @"Show GUI")];
    }
}

void installGuiVisibilityMenu(GuiVisibilityToggleCallback callback, bool gui_visible) {
    if (!guiMenuTarget) {
        guiMenuTarget = [[GuiVisibilityMenuTarget alloc] init];
    }
    guiMenuTarget->callback = callback;

    NSMenu *mainMenu = [NSApp mainMenu];
    if (!mainMenu) {
        mainMenu = [[NSMenu alloc] initWithTitle:@"Main Menu"];
        [NSApp setMainMenu:mainMenu];
    }

    NSMenuItem *viewMenuItem = nil;
    for (NSMenuItem *item in [mainMenu itemArray]) {
        if ([[item title] isEqualToString:@"View"]) {
            viewMenuItem = item;
            break;
        }
    }
    if (!viewMenuItem) {
        viewMenuItem = [[NSMenuItem alloc] initWithTitle:@"View" action:nil keyEquivalent:@""];
        NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
        [viewMenuItem setSubmenu:viewMenu];
        [mainMenu addItem:viewMenuItem];
    }

    if (!guiMenuTarget->toggleItem) {
        guiMenuTarget->toggleItem = [[NSMenuItem alloc]
            initWithTitle:@"Hide GUI"
            action:@selector(toggleGui:)
            keyEquivalent:@"g"];
        [guiMenuTarget->toggleItem setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
        [guiMenuTarget->toggleItem setTarget:guiMenuTarget];
        [[viewMenuItem submenu] addItem:guiMenuTarget->toggleItem];
    }
    setMenuTitle(gui_visible);
}

void updateGuiVisibilityMenu(bool gui_visible) {
    setMenuTitle(gui_visible);
}
