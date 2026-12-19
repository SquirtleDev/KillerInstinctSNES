#import <UIKit/UIKit.h>
/* Strong KiHaptic for Apple platforms; src/ki_features.c provides a weak
 * no-op elsewhere. strength 1 = button press (light), 2 = hit (heavy). */
void KiHaptic(int strength) {
  static UIImpactFeedbackGenerator *light, *heavy;
  dispatch_async(dispatch_get_main_queue(), ^{
    if (!light) {
      light = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
      heavy = [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];
      [light prepare]; [heavy prepare];
    }
    if (strength >= 2) [heavy impactOccurred]; else [light impactOccurred];
  });
}
