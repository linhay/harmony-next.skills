import nativeNode from 'libentry.so';
import { NodeContent } from '@kit.ArkUI';

@Entry
@Component
struct Index {
  private rootSlot: NodeContent = new NodeContent();
  @State showNative: boolean = false;

  private toggleNative(): void {
    this.showNative = !this.showNative;
    if (this.showNative) {
      nativeNode.createNativeRoot(this.rootSlot);
    } else {
      nativeNode.destroyNativeRoot();
    }
  }

  build() {
    Column() {
      Button(this.showNative ? 'Hide Rust UI' : 'Show Rust UI')
        .onClick(() => this.toggleNative())
      Row() {
        ContentSlot(this.rootSlot)
      }
      .layoutWeight(1)
    }
    .width('100%')
    .height('100%')
  }
}
