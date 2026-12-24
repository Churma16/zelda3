// iOS 27 stops an app that does not use the scene life cycle. SDL2 does not use it: it makes
// each window without a scene, and such a window does not show. This delegate, which
// Info.plist names, gives the app's one scene to each window when the window shows.
#import <UIKit/UIKit.h>
#import "Host.h"

@interface Zelda3SceneDelegate : UIResponder <UIWindowSceneDelegate>
@end

@implementation Zelda3SceneDelegate

- (void)scene:(UIScene *)scene willConnectToSession:(UISceneSession *)session
      options:(UISceneConnectionOptions *)options {
  [NSNotificationCenter.defaultCenter addObserverForName:UIWindowDidBecomeVisibleNotification object:nil queue:nil
                                              usingBlock:^(NSNotification *note) {
    UIWindow *window = note.object;
    if (!window.windowScene) {
      window.windowScene = (UIWindowScene *)scene;
      // SDL2 made it the key window before it had a scene, and that did nothing.
      [window makeKeyWindow];
      // SDL2's view controller moves the game's view for the on-screen keyboard, which the game
      // does not use. It can outlive its window when the game starts again, and the next news
      // of the keyboard then ends the app: it reads the old window.
      [NSNotificationCenter.defaultCenter removeObserver:window.rootViewController];
    }
  }];
}

// iPadOS can end the app at any time once it is not in front, and the game gets no quit event.
// So the game saves when it loses the focus. That is before the background, and it is all that
// happens when another app's window opens over the game: the scene then stays in the foreground.
- (void)sceneWillResignActive:(UIScene *)scene {
  Zelda3_Autosave(false);
  Host_SyncSaves(0);
}

// The player can come back from a game on another device.
- (void)sceneDidBecomeActive:(UIScene *)scene {
  Host_SyncSaves(0);
}

@end
