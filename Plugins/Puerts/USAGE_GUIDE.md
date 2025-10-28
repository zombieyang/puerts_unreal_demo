# Puerts（Unreal）使用指引（Plugin 通用）

该指引面向 Puerts Unreal 插件的通用用法，涵盖启用、脚本运行、类型与常见交互模式。示例代码以独立片段呈现，可直接在你的工程中使用。

## 安装与启用

- 在 Unreal 项目中启用 `Puerts` 插件，并根据官方说明安装 JS 引擎（如 v8/quickjs）。
- 将脚本目录（例如 `Content/JavaScript`）作为模块加载根，供运行时加载 `.js` 文件。

## TypeScript 支持

- 类型声明位于：
  - `Plugins/Puerts/Typing/ue/index.d.ts`
  - `Plugins/Puerts/Typing/ue/puerts.d.ts`
  - `Plugins/Puerts/Typing/ue/puerts_decorators.d.ts`
- 典型导入：
  ```ts
  import * as UE from 'ue';
  import {argv, $ref, $unref, $set, blueprint, toManualReleaseDelegate, releaseManualReleaseDelegate} from 'puerts';
  ```

## 运行时启动（C++）

- 在合适位置（如 GameInstance/Subsystem）创建 `FJsEnv` 并启动入口脚本：
  ```cpp
  TSharedPtr<puerts::FJsEnv> JsEnv = MakeShared<puerts::FJsEnv>(
      std::make_unique<puerts::DefaultJSModuleLoader>(TEXT("JavaScript")),
      std::make_shared<puerts::FDefaultLogger>(),
      8080 // 可选：调试端口
  );

  TArray<TPair<FString, UObject*>> Args;
  Args.Add({TEXT("GameInstance"), this});
  JsEnv->Start(TEXT("Entry"), Args); // Entry.js
  ```
- 在脚本端可通过 `argv.getByName("GameInstance")` 获取传入的 `UObject`。

## 蓝图与引擎 API

- 生成 Actor：
  ```ts
  const GI = argv.getByName('GameInstance') as UE.GameInstance;
  const actor = UE.GameplayStatics.BeginDeferredActorSpawnFromClass(GI, UE.Actor.StaticClass(), undefined);
  UE.GameplayStatics.FinishSpawningActor(actor, undefined);
  ```
- 蓝图类/结构体加载与释放：
  ```ts
  blueprint.load(UE.Game.StarterContent.TestBlueprint.TestBlueprint_C);
  const BP = UE.Game.StarterContent.TestBlueprint.TestBlueprint_C;
  const spawned = UE.GameplayStatics.BeginDeferredActorSpawnFromClass(GI, BP.StaticClass(), undefined);
  UE.GameplayStatics.FinishSpawningActor(spawned, undefined);
  blueprint.unload(BP); // 不再使用时释放

  blueprint.load(UE.Game.StarterContent.TestStruct.TestStruct);
  const TestStruct = UE.Game.StarterContent.TestStruct.TestStruct;
  const s = new TestStruct();
  s.age = 10; s.speed = 5;
  blueprint.unload(TestStruct);
  ```

## 引用参数与委托

- 引用参数（in/out）：
  ```ts
  const vref = $ref(new UE.Vector(1, 2, 3));
  someObj.Bar2(vref);
  someObj.Bar($unref(vref));
  ```
- 委托/事件：
  ```ts
  function onInt(i:number){ console.warn('cb', i); }
  actor.NotifyWithInt.Add(onInt);
  actor.NotifyWithInt.Broadcast(123);

  actor.NotifyWithRefString.Bind((sref)=>{ $set(sref, 'out value'); });
  const sr = $ref('in');
  actor.NotifyWithRefString.Execute(sr);

  // 将 JS 函数作为委托并手动管理生命周期
  function IsJohn(s:string){ return s === 'John'; }
  obj.PassJsFunctionAsDelegate(toManualReleaseDelegate(IsJohn));
  releaseManualReleaseDelegate(IsJohn);
  ```

## 容器与二进制

- 定长数组与容器：
  ```ts
  const arr = someObj.MyArray as UE.TArray<number>;
  arr.Add(888); arr.Set(0, 7);

  const set = someObj.MySet as UE.TSet<string>;
  set.Contains('John');

  const map = someObj.MyMap as UE.TMap<string, number>;
  map.Add('Che', 10);
  ```
- 二进制数据：
  ```ts
  const ab = someObj.ArrayBuffer;
  const u8 = new Uint8Array(ab);
  someObj.ArrayBufferTest(u8.buffer);
  ```

## TypeScript 继承 UClass

- 支持 TS 类继承原生 UClass 并覆盖父类函数：
  ```ts
  class MyActor extends UE.Actor {
    tickCount:number;
    Constructor(){ this.PrimaryActorTick.bCanEverTick = true; this.tickCount = 0; }
    ReceiveBeginPlay(){ console.log('begin'); }
    ReceiveTick(dt:number){ if(this.tickCount++%100===0) console.log('tick', dt); }
  }
  // 说明：旧的 `makeUClass` 已废弃，推荐使用 mixin 或在蓝图类上进行 TS 侧扩展。
  ```

## Mixin（蓝图/原生类）

- 将 TS 方法混入蓝图类：
  ```ts
  const ucls = UE.Class.Load('/Game/StarterContent/MixinTest.MixinTest_C');
  const MixinTest = blueprint.tojs<typeof UE.Game.StarterContent.MixinTest.MixinTest_C>(ucls);
  class Loggable { Log(msg:string){ console.log(this.GetName(), msg); } }
  const WithMixin = blueprint.mixin(MixinTest, Loggable);
  ```
- 混入原生类以覆盖 `BlueprintNativeEvent/BlueprintImplementableEvent`：
  ```ts
  class Calc { Mult(x:number,y:number){ return x*y; } Div(x:number,y:number){ return x/y; } }
  blueprint.mixin(UE.MainObject, Calc);
  ```

## 静态 Binding（可选，性能）

- 通过 `Plugins/Puerts/Generator` 可生成 C++ Wrap 与 TS 声明，以获得更高性能的静态绑定。
- 反射绑定无需生成代码即可访问蓝图接口；静态绑定适用于热路径优化，生成配置与黑名单见生成器说明。

## 调试与打包

- 调试：在创建 `FJsEnv` 时指定端口，必要时调用 `WaitDebugger()`；脚本侧可用 `debugger` 语句触发。
- 打包：将脚本目录（如 `Content/JavaScript`）加入打包的非资产目录列表，确保 `.js` 文件被包含。
- 异常捕获：
  ```ts
  import {on} from 'puerts';
  on('unhandledRejection', (reason)=>console.log('unhandledRejection', reason));
  ```

## 注意事项

- 使用 `blueprint.load` 后在不需要时 `blueprint.unload` 释放内存。
- `blueprint.tojs` 生成类与其原始 `UClass` 需保持生命周期一致，避免 UE GC 后脚本仍持有引用。
- 避免使用过时 API（如 `makeUClass`）；优先采用 mixin 或直接在蓝图类上做 TS 扩展。

