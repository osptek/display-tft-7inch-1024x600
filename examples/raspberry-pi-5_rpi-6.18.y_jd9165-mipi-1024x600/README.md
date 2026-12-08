# 1. 准备工作

```
# 更新软件包列表
sudo apt update

# 安装编译工具链与匹配的内核头文件
sudo apt install build-essential linux-headers-$(uname -r)

# 创建文件夹并进入
mkdir jd9165-gt1151-1024x600 && cd jd9165-gt1151-1024x600
```

# 2. 驱动源码（panel-jd9165-1024x600.c）

```
sudo nano panel-jd9165-1024x600.c
```


# 3. Makefile

```
sudo nano Makefile
```

```
obj-m += panel-jd9165-1024x600.o

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
```

> 编译：

```
make clean
make
```

```
sudo mkdir -p /lib/modules/$(uname -r)/kernel/drivers/gpu/drm/panel/
sudo cp panel-jd9165-1024x600.ko /lib/modules/$(uname -r)/kernel/drivers/gpu/drm/panel/

sudo depmod -a
```

# 4. 设备树 Overlay（vc4-kms-dsi-jd9165-gt1151-1024x600-overlay.dts）

```
sudo nano vc4-kms-dsi-jd9165-gt1151-1024x600-overlay.dts
```

> 编译并安装：

```
dtc -I dts -O dtb -o vc4-kms-dsi-jd9165-gt1151-1024x600-overlay.dtbo vc4-kms-dsi-jd9165-gt1151-1024x600-overlay.dts

sudo cp vc4-kms-dsi-jd9165-gt1151-1024x600-overlay.dtbo /boot/firmware/overlays/
```


# 5. 启用

> 编辑 /boot/firmware/config.txt，添加：

```
sudo nano  /boot/firmware/config.txt
```



```
# 关闭自动检测，避免和手动 overlay 冲突
display_auto_detect=0

dtoverlay=vc4-kms-v3d

dtoverlay=vc4-kms-dsi-jd9165-gt1151-1024x600-overlay

# 忽略官方 LCD
ignore_lcd=1
```

> 重启：

```
sudo reboot
```