# React UMG 指南

本指南聚焦于如何在 `react-umg` 中编写贴近 Unreal 原生体验的 UMG 界面，帮助你把 JSX 写法转化为准确的 UMG 布局、样式和交互。

## 基础流程

1. 以 `CanvasPanel` 作为根容器，匹配 UMG 中的绝对定位画布。
2. 为每一个需要指定位置的子控件提供对应的 Slot 数据（例如 `CanvasPanelSlot`）。
3. 使用 `ReactUMG.render` 将界面挂载到游戏世界。卸载或替换界面时调用 `ReactUMG.unmount`。

```tsx
const rootSlot: CanvasPanelSlot = {
  LayoutData: {
    Offsets: { Left: 80, Top: 60, Right: 420, Bottom: 40 },
    Anchors: { Minimum: { X: 0, Y: 0 }, Maximum: { X: 0, Y: 0 } },
    Alignment: { X: 0, Y: 0 }
  }
};

const HUD = () => (
  <CanvasPanel>
    <VerticalBox Slot={rootSlot}>
      <TextBlock Text="HP" />
      <ProgressBar Percent={0.75} />
    </VerticalBox>
  </CanvasPanel>
);
```

## 控件与 Unreal 对照

| 控件 | UMG 原型 | 要点 |
|------|----------|------|
| `CanvasPanel` | `UCanvasPanel` | 适合固定位置或锚点布局，注意 Offsets 与 Anchors 搭配。 |
| `VerticalBox` / `HorizontalBox` | `UVerticalBox` / `UHorizontalBox` | 自动排列子项，可通过 Slot 指定 Padding、Size。 |
| `Overlay`, `GridPanel` | 对应同名 UMG 控件 | 适合复杂叠加与网格布局。 |
| `Button` | `UButton` | 绑定 `OnClicked`、`OnHovered` 等事件；若需自定义外观可嵌套 `ButtonSlot` 内的子控件。 |
| `TextBlock` | `UTextBlock` | 设置 `Text`、`ColorAndOpacity`、`Font` 等属性。 |
| `Image` / `TextureImage` | `UImage` | 使用 `Brush`、`BrushTintColor` 配置贴图与颜色。 |
| `ProgressBar`, `Slider`, `SpinBox` | 对应 UMG 控件 | 直接设置数值属性（`Percent`、`Value` 等），事件与原版一致。 |

### Slot 配置

- `CanvasPanelSlot.LayoutData.Offsets`：指定离锚点的距离；Right/Bottom 为宽高（与蓝图一致）。
- `Anchors`：配置相对父节点的锚点。用于实现自适应移动/缩放时必填。
- `Alignment`：控件相对自身枢轴的位置，常用于居中 (`{X:0.5,Y:0.5}`)。
- `HorizontalBoxSlot.Size`、`VerticalBoxSlot.Size`：可设置 `SizeRule` 为 `Fill` 或 `Auto`，实现分栏布局。

## 样式与资源

- UMG 的 Brush 体系在 `react-umg` 中以对象形式表示，例如：
  ```ts
  const brush = { ResourceObject: UE.StaticLoadObject(...), DrawAs: ESlateBrushDrawType.Image };
  ```
- 字体使用 `Font: { TypefaceFontName, Size, FontObject }`，可直接复用项目中的 `SlateFontInfo`。
- 若需要动态切换贴图或颜色，优先放在 state 中控制 Brush/Tint 字段，而不是频繁创建新控件。

## 事件与交互

- `Button.OnClicked`、`Slider.OnValueChanged` 等事件签名与 Blueprint/C++ 完全一致。参数类型保持 Unreal 类型（如 `FGeometry`、`FKey`）。
- 需要与外部系统交互时，可调用 puerts 暴露的 C++/蓝图函数，例如：
  ```ts
  Button OnClicked={() => GameplaySubsystem.BroadcastClick()}
  ```
- 用 `OnHovered`、`OnPressed` 定义视觉反馈时，记得在事件里切换对应的 Brush 或样式数据。

## 与蓝图/动画协作

- UMG 动画（Widget Animation）无法直接在 React 组件中编写，可通过暴露的蓝图函数触发。例如在 C++/蓝图中提供 `PlayAnimationByName`，再在事件里调用。
- 若需要绑定蓝图变量到 UI，可在 React 侧通过 props 或上下文统一读取这些变量，避免两边重复维护状态。
- 使用 `SlateVisibility` 控制显隐，可以通过 `SetVisibility` 常量值（如 `SlateVisibility.Visible`）。

## 构建复杂界面的建议

- 按功能拆分容器：HUD、背包、聊天窗口等各自有根节点，减少 Slot 冲突。
- 事先规划锚点：跨分辨率界面应优先用 Anchors+Alignment，避免纯 Offsets 布局。
- 复用 Slot 模板：将常用的 `CanvasPanelSlot`、`HorizontalBoxSlot` 定义成常量，保证多个界面保持一致对齐。
- 控制层级：UMG 遵循添加顺序决定 ZOrder；对叠加层使用 `ZOrder` 或 `Overlay`，避免控件被遮挡。
- 与原生样式同步：照搬项目现有的 `WidgetStyle` 参数，保持与 Blueprint UI 风格一致。

## 排错清单

- **Widget 不显示**：检查 Slot Offsets 是否为零、Anchors 是否正确；确认父节点确实添加到 `CanvasPanel`。
- **事件未触发**：确保控件在可交互层（`Visibility` 为 `Visible` 或 `HitTestInvisible`），并确认没有遮挡层拦截输入。
- **贴图缺失**：确认资源路径正确，且对应的 `UTexture2D` 已经加载。必要时在 C++/蓝图层预加载。
- **布局错位**：在 PIE 启动后打开 UMG 调试器，观察实际的 Anchors、Geometry，定位是 Slot 还是父布局问题。
- **性能问题**：大量动态创建 Widget 时，考虑复用或延迟加载；动画频繁更新时尽量在蓝图侧处理。

## 延伸阅读

- Unreal 官方 UMG 文档：控件属性、Slot 说明、动画系统。
- 项目内蓝图或 C++ UI 代码：了解既有的样式和交互习惯。
- puerts 官方示例：展示 TypeScript 与 Unreal 交互的最佳实践。

牢记：React 仅是构建语法，核心仍是正确使用 UMG 控件与 Slot。掌握 Unreal 的布局与资源规则，才能让 ReactUMG 界面与原生 UMG 保持一致的表现力。
