# 第一步：修改设备树 DTS 节点

打开 `vanxoak-hd-rk3506-evb-mipi-1024x600.dtsi`，找到 `&i2c2` 节点

```
// TOUCH
&i2c2 {
	status = "okay";
	pinctrl-names = "default";
	pinctrl-0 = <&rm_io4_i2c2_scl &rm_io5_i2c2_sda>;

        gt1151: gt1151@14 {
		status = "okay";
		compatible = "goodix,gt1151";
		reg = <0x14>;/* 或 0x5d，以实际硬件电平为准 */
		pinctrl-names = "default";
		pinctrl-0 = <&tp_int_gpio>;

		/* 若原理图不是 gpio1，请修改此处组号 */
		interrupt-parent = <&gpio1>;
		interrupts = <RK_PC2 IRQ_TYPE_EDGE_FALLING>;

		touchscreen-size-x = <1024>;
		touchscreen-size-y = <600>;

		/* 坐标翻转/镜像（按需开启） */
		// touchscreen-inverted-x;
		// touchscreen-inverted-y;
		// touchscreen-swapped-x-y;
	};
};

&pinctrl {
        touch {
		tp_int_gpio: tp_int_gpio {
			/* 若原理图不是 gpio1，请修改此处组号 */
			rockchip,pins = <1 RK_PC2 RK_FUNC_GPIO &pcfg_pull_none>;
		};
	};
	
	mipi_lcd{
		mipi_pwren_gpio: mipi_pwren_gpio {
			rockchip,pins = <1 RK_PB0 RK_FUNC_GPIO &pcfg_pull_none>;
		};
	};
};
```

# 第二步：重新编译内核与固件

在 SDK 根目录下重新编译：

```
cd /home/jin/rk3506-work/rk3506_linux6.1_sdk_v1.2.0_evb/
./build.sh 
```

# 第三步：检查触摸坐标


**查看触摸屏对应的设备节点**：

```
cat /proc/bus/input/devices | grep -A 5 -i "goodix"
```

查看输出中的 `Handlers=eventX`（例如 `event0 或 `event1`）。

**运行 evtest**：

```
evtest /dev/input/event0
```

**测试坐标**： 用手指触摸屏幕，终端会实时刷出类似如下的坐标数据：

```
Event: time 1698234567.123456, type 3 (EV_ABS), code 53 (ABS_MT_POSITION_X), value 240
Event: time 1698234567.123456, type 3 (EV_ABS), code 54 (ABS_MT_POSITION_Y), value 380
Event: time 1698234567.123456, type 1 (EV_KEY), code 330 (BTN_TOUCH), value 1
```

`ABS_MT_POSITION_X` 的 `value` 即为当前 X 轴坐标（0 ~ 1023）。

`ABS_MT_POSITION_Y` 的 `value` 即为当前 Y 轴坐标（0 ~ 599）。