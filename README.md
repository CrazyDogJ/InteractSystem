# InteractSystem · UE 5.8

## 在 Pawn 上接入

1. 启用 GameplayAbilities、StencilManager 和 InteractSystem。在 Pawn 或 Character 蓝图上添加 **Interact Component**。要复写组件函数，可以先从 `UInteractComponent` 创建蓝图子类，再把子类挂到 Pawn。
2. 由项目初始化 Ability System Component 的 Owner 和 Avatar。组件会在权威端查找 Pawn 上的 ASC，并支持以 Pawn 为 Avatar 的 PlayerState ASC。若初始化较晚，组件会重试。默认授予 `UGA_Interact`，SourceObject 是交互组件。销毁组件时只撤销自己授予的能力。
3. 在组件中复写 **Get Interact Input ID**，为交互选一个项目中未占用的整数。默认 `-1` 表示未分配。把一次按下和一次松开分别送入 ASC 的 `AbilityLocalInputPressed(ID)` 和 `AbilityLocalInputReleased(ID)`。不要每帧重复发送按下。Toggle 的第二次按下需要转发给已经激活的能力。仅调用 TryActivateAbility 无法提供这些后续输入。
4. 设置 **Interact Widget Class** 和 **Interact Post Process Material**。主控件继承 `UInteractUserWidget`，材质使用 Post Process 域。两项默认留空。组件只为实际拥有本地玩家的 Pawn 创建主控件和相机修改器。主控件进入对应玩家的屏幕区域。失去控制、组件销毁时清理显示。
5. 项目需要启用支持 Stencil 的 Custom Depth。将组件的 Stencil Value 与后期处理材质采样的值对齐。默认来源标签为 `Stencil.Interact`，值为 1，优先级为 0。其他系统使用不同的 Source Tag，以便各自独立移除。

如需保留默认交互协议，自定义能力应继承 `UGA_Interact`。若直接替换为其他 Gameplay Ability，则由替换能力实现交互流程。插件不会迁移项目已有的 GA_Interact 蓝图或重绑输入。

## 交互目标

在 Actor 蓝图上实现 **Interact Interface**。接口统一接收发起交互的 Pawn、交互组件和 HitResult。默认从玩家相机沿视线检测 500 cm，忽略自身。Query 类函数可能在一帧内多次调用，应避免在 CanInteract 或 GetInteractAlpha 中累计进度或修改状态。

| 类型 | 输入和事件 |
| --- | --- |
| Instant | 按下后调用 InteractStart 并结束能力 |
| Hold | 按下后调用 InteractStart。提前松开只调用 InteractReleased。Alpha 达到 1 调用 InteractFinish。改变 Focus、CanInteract 失效或被强制中断时调用 InteractCancelled |
| Toggle | 首次按下调用 InteractStart，第二次按下对原目标调用 InteractFinish。视线移开时保留原目标提示，屏蔽其他目标提示 |

在组件的 **Interact → Stencil → Toggle Highlight Mode** 中设置 Toggle 交互期间的高亮。默认 Disabled 关闭本组件的交互高亮。Interacting Actor Only 仅在瞄准原交互目标时高亮。Any Focused Actor 高亮当前瞄准的任意交互对象，包括 CanInteract 为 false 的对象。三种模式都不会切换主控件和退出输入的目标，退出 Toggle 后恢复普通高亮。

- GetInteractType 默认为 Instant。实现 CanInteract 决定是否允许开始和继续。已经占用的座位要对当前使用者继续返回 true，否则会自动取消。
- Hold 默认由每个交互组件独立计时。完成与 CanInteract 失效同时发生时优先完成。默认 ShouldInterruptInteract 只对比 Actor，蓝图可复写。不同命中组件仍视为同一个 Focus，相关 TODO 位于 InteractDisplay.cpp 和 InteractComponent.cpp。
- 交互期间接口收到开始时的 HitResult。GetCurrentFocusHitResult 返回实时结果。GetCurrentFocusActor 表示射线命中，GetCurrentInteractingActor 表示实际操作的对象，GetCurrentDisplayActor 表示提示所属对象。
- CancelInteract 可主动取消。强制提前完成 Hold 应在服务器调用 FinishInteract。拥有端只在进度达到 1 时预测完成，服务器独立读取自己的进度。
- `GAS.Conditions.BlockInteract` 阻止激活并取消正在进行的交互。插件注册这个 Native Gameplay Tag。

## Hold 进度与蓝图升级

### 默认计时

在目标的 **Get Interact Type** 中返回 Hold，并将 **Hold Time** 设为所需秒数。默认 1 秒，未接线、非正数和非有限值也按 1 秒处理。Instant 和 Toggle 忽略该参数。无需实现 **Get Interact Alpha** 即可使用默认计时。

进入 Hold 时固定本次时长。在 InteractStart 返回后，组件调用一次 **Get Interact Alpha**，按布尔返回值 **Use Custom Alpha** 固定本次进度来源。

- **false** 表示使用组件计时。组件每次 Tick 累加游戏时间，进度为累计时间除以本次时长，范围限定在 0～1。同一 Actor 上的多名玩家各自计时。松开时的检查不重复累计时间。
- **true** 表示使用 Actor 自定义进度。组件持续采样 **Out Alpha**，忽略后续布尔变化。即使布尔值后来变为 false，也应继续输出正确的数值。自定义模式下 Hold Time 不会强制完成。进度限制到 0～1，非有限值按 0 处理。

时长和来源的修改在下一次 Hold 生效。拥有端和权威端分别取值和计算，不逐帧复制 Alpha。两端应使用一致的时长与来源配置，服务器独立判定是否完成。

### UI 读取

从当前玩家的 **Interact Component** 获取以下值，查询不会调用 Actor 接口。复用的状态控件应由申请方传入对应玩家的组件引用，归还时解除事件绑定。

| 蓝图函数或委托 | 用途 |
| --- | --- |
| Get Current Interact Alpha | 当前进度，直接连接到进度条 Percent |
| Get Current Hold Time | 开始时固定的时长，单位为秒 |
| Get Remaining Hold Time | 按时长 × (1 − Alpha) 计算剩余秒数，自定义进度下只作线性估计 |
| On Interact Alpha Changed | 缓存值变化时通知，可直接使用事件参数更新进度条 |

自然完成时先广播 1。完成、提前松开、取消或当前预测被拒绝时，组件在终止事件前清空本次计时，上述三个查询均返回 0。如果 Alpha 发生变化，会广播 0。需要播放完成反馈时绑定 OnInteractFinished。Hold 和 Toggle 目标结束生命周期时会立即取消并释放能力与蒙太奇请求，组件保留逐帧失效检查。已销毁的目标不会再收到接口调用，组件取消委托的目标可能为空。

### 从旧版升级

1. 刷新并编译实现 GetInteractType 的蓝图节点，按需设置 Hold Time。
2. 旧版 GetInteractAlpha 的浮点返回引脚已改为布尔类型。要保留旧进度逻辑，把原来的浮点连接移到 Out Alpha，勾选 Use Custom Alpha。要使用默认计时则断开旧连接，保持布尔值为 false。
3. 将 UI 中直接查询 Actor 的 GetInteractAlpha 调用替换为组件的 GetCurrentInteractAlpha。原生 C++ 实现也需要更新两个接口的 `_Implementation` 函数签名。

## 主控件与可复用子控件

1. 被交互 Actor 在 **Get Interact State Widget** 里自行申请 `UInteractStateUserWidget` 实例、设置 InteractActor 和业务参数，再返回对象。只在本地显示目标变化且主控件存在时申请。没有状态控件时可返回空。
2. 主控件实现 **On Interact Focus Changed**。CurrentFocusActor 有效时将传入实例添加到合适的容器。CurrentFocusActor 为空时从容器移除旧实例、清空引用并由蓝图归还。切换 A → B 时，先通知空目标，再向 B 申请实例。
3. **On Can Interact Changed** 与组件同名委托都使用目标 CanInteract 和本地 GAS 的综合结果。添加或移除 `GAS.Conditions.BlockInteract` 会立即重新判断，即使当前没有激活能力。其他能力标签限制和输入阻止在本地显示刷新时检查。新目标会收到一次初始值，之后只在最终结果变化时通知。解除阻止时若目标仍不可用，结果保持 false。高亮与 Focus 规则不变。
4. 主控件可通过 InteractComponent 绑定进度和交互事件。插件不依赖 UserWidgetsReuse，申请和归还均由你的蓝图决定。

## 联网与恢复

- Pawn、交互组件和 ASC 需支持复制。客户端提交的目标必须能在服务器解析。拥有端预测，权威端核验目标、交互类型、CanInteract 和 ValidateInteractTarget。默认从 Pawn 位置向目标 Actor 的碰撞包围盒中心检测距离与遮挡，忽略双方，距离 500 cm，通道 Visibility。大型 Actor 或特殊相机可分别复写检测与验证。对业务敏感的命中部位或物品状态应在服务端额外核实。
- Hold 持续验证，完成前再次验证。Toggle 只在开始时验证距离与遮挡。服务器拒绝预测时，拥有端通过 InteractNetworkInvalid 回滚这次请求，不再为同一次拒绝额外调用 InteractCancelled。即时交互也可收到迟到的拒绝。发物品、扣款等不可逆操作应留在权威端执行。
- 交互 Actor 调用 `RequestInteractMontage(Montage, SectionName, bPlayImmediately)`。只保存一个恢复请求，后一次覆盖前一次。false 用于已有入场动画、仅需记录循环段的场合。true 会立即播放。由权威端记录的请求会复制给其他客户端，重新进入网络相关范围后按指定 Section 恢复，不保存播放时间。应使用网络两端都可解析的蒙太奇资产。
- Character 默认使用主 Mesh，其他 Pawn 使用第一个 SkeletalMeshComponent。动画蓝图需要匹配的 Slot，循环由蒙太奇资源设置。ClearInteractMontage 只清除记录，StopInteractMontage 停止指定动画并清除记录，RestoreInteractMontage 可手动恢复。交互结束会自动清除原请求，避免误停退出动画。

## 通用 TargetData 扩展

在交互组件的派生类中覆写以下两个函数。目标 Actor 的接口签名保持不变。默认请求仍使用单个 SingleTargetHit，不需要改已有的 Instant、Hold 和 Toggle 目标。

1. `Build Interact Target Data(TargetActor, HitResult, OutData)` 在发起端选定目标后、Commit 前调用一次。返回 false 取消发起。普通目标返回 true 并留下空 Data。需要额外参数时，使用 `Make Interact Selection(Type, Index, Revision)` 生成一份 Data。Type 为项目标签，Index 和 Revision 是两个 int32，每次执行产生新的 RequestId。不要在每帧可交互性查询里创建请求。
2. `Validate Interact Target Data(TargetActor, HitResult, Data)` 在权威端 Commit 前执行，包含本地主机路径。默认只接受空 Data。项目需依据服务器上的目标决定是否强制要求附件，先调用 `Read Interact Selection`，校验返回值、类型、索引范围、版本、权限、距离和业务条件。不要让客户端指定用户身份。未知类型、缺少必需附件或普通目标携带意外附件均应返回 false。
3. `Get Interact Target Data` 在 Start、进行中及结束事件中读取对应数据。将它接到 `Read Interact Selection` 获取 Type、Index、Revision、RequestId。即使旧请求较晚触发 Network Invalid，该回调仍持有旧数据。先比较 RequestId，再撤销本次预测。空附件用 `Has Interact Target Data` 检查。
4. C++ 可传一个自定义的 FGameplayAbilityTargetData 派生结构，需实现 GetScriptStruct、NetSerialize、WithNetSerializer 和服务器类型白名单。GAS 包中第 0 项始终是原有命中，第 1 项可选，组件只把附件交给项目。委托和接口中的数据按只读使用。多个附件、未初始化的内置选择 ID 或畸形命中会被拒绝。

该扩展只负责传递本次请求。权威端在 Start 后的实际业务申请仍可能失败，此时调用 Cancel Interact。成功结果或状态同步由相应业务组件负责。测试过滤器为 `InteractSystem.TargetData`。
