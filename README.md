# JJK Alarm Buddy

![A dark lake with blue and violet flames floating over it](screens/night.png)

A small desk clock with alarms, study time, an exercise countdown and timers of your own.
You can add your own pictures and sounds. It needs one part and no soldering.

![The clock, the Pat screen, a running timer and a ringing alarm](screens/main.png)

- Board: Freenove 2.8" ESP32-S3 touch screen (FNK0104B)
- Software: Arduino IDE, "esp32" by Espressif Systems 3.3.0, "LovyanGFX" 1.3.2

## Load it

1. Open `DeskBuddy/DeskBuddy.ino`. (`FirstTest/FirstTest.ino` checks a new board.)
2. In the Tools menu choose:

| Setting | Value |
| --- | --- |
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Enabled |
| Flash Size | 16MB |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |
| PSRAM | OPI PSRAM |

Check these again when you open a new copy: Arduino can put them back to its defaults.

3. Choose the port with `usbmodem` in its name (on a Mac) and press Upload.
4. If the screen stays black after the upload, press RESET once.

If Arduino says "Sketch too big" with a maximum of 1310720 bytes, the Partition Scheme went back to the default.
Choose `16M Flash (3MB APP/9.9MB FATFS)` again and upload.

## Use it

| You do | It does |
| --- | --- |
| Tap on a timer | Starts or pauses it |
| Tap on the Pat screen | The buddy says hello. Happy and Excited choose the mood. Tap again to end it |
| Tap the house | Goes back to the clock. A running timer goes on |
| Tap the arrow, top right | Next screen: clock, Pat, study, exercise, your own timers. While a timer runs: clock, Pat and that timer |
| Hold 1 second | Resets a timer. On the clock: ends a snooze |
| Tap - or + | Changes the length |
| Tap the three lines | Opens the menu: alarms, timers, pictures, sounds, settings |

Study is 45 minutes with a 10 minute break, and exercise is 30 minutes. When an alarm rings,
press "5 more minutes" or "Stop".

The clock is the home screen. A screen that nobody uses goes back to it after two minutes.

![The menu, the WiFi list and the keyboard](screens/menu-and-wifi.png)

## WiFi

Press "Choose my WiFi" on the clock screen (later: menu, Settings, WiFi). Tap your network (2.4 GHz), type its
password and press Connect. The clock then sets itself. "123" has the numbers and signs, "#%" has more signs, and
"AZERTY" changes to QWERTY. Networks that ask for a user name, such as at a school or company, do not work.

With a phone instead: press "WiFi with a phone", scan the code, and a page opens. If not, open
`http://192.168.4.1`. Each board makes its own password for this and shows it on its screen.

Without WiFi, press "Set the time by hand". The clock then has to be set again after unplugging.

## Your own pictures, sounds and name

With WiFi, open `http://deskbuddy.local` on a phone or computer in the same network. There you can send pictures
(up to 6) and sounds (up to 5, 30 seconds each), and type the name the buddy says hello to. Then choose them on the
buddy in the menu, under Pictures and Sounds. They stay inside the board.

## What stays private

The home WiFi name and password are typed on the buddy and kept only inside the board. They are never in this code.
Git leaves out the folder `DeskBuddy/src`, so files you keep there stay on your computer.

The night picture was drawn for this project. The screens above come from a simulation.
This is a hobby project and not connected to any anime, studio or publisher.
