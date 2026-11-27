from pathlib import Path
import subprocess, tempfile, os, re
root=Path(__file__).resolve().parent.parent
source=root/'Core/Src/main.c'
if not source.exists(): source=root/'main.c'
s=source.read_text(encoding='utf-8')
def section(name): return s.split('/* USER CODE BEGIN '+name+' */',1)[1].split('/* USER CODE END '+name+' */',1)[0]
code='''#include <stdint.h>
#include <stdio.h>
#include <assert.h>
typedef int GPIO_PinState;
#define GPIO_PIN_SET 1
#define GPIO_PIN_RESET 0
#define ALARM_LED_GPIO_Port 0
#define BUZZER_GPIO_Port 0
#define RESET_BUTTON_GPIO_Port 0
#define ALARM_LED_Pin 1
#define BUZZER_Pin 2
#define RESET_BUTTON_Pin 3
static int led, buzzer, button=1;
static uint32_t tick;
static void HAL_GPIO_WritePin(int port,int pin,int value){(void)port; if(pin==1)led=value;else buzzer=value;}
static int HAL_GPIO_ReadPin(int port,int pin){(void)port;(void)pin;return button;}
static uint32_t HAL_GetTick(void){return tick;}
'''+section('PTD')+section('PD').replace('#define SIMULATION_MODE       0U','#define SIMULATION_MODE       1U')+section('PV')
body=section('0'); code+=body.split('static void SendSensorData(void)')[0]
code+='''
static void sample(uint32_t s,uint32_t t){simulatedSmoke=s;simulatedTemperature=t;ReadSensors();CheckAlarm();}
static void expect(SystemState_t state,int output,const char *name){assert(systemState==state);assert(led==output && buzzer==output);puts(name);}
static void press(void){button=0;HandleResetButton();tick+=50;HandleResetButton();button=1;HandleResetButton();tick+=50;HandleResetButton();}
int main(void){
(void)sensorReadFlag;
sample(1000,1000);expect(SYSTEM_NORMAL,0,"PASS normal");
sample(2000,1000);sample(2100,1000);expect(SYSTEM_NORMAL,0,"PASS two samples");
sample(1000,1000);assert(smokeExceedCount==0);puts("PASS interrupted sequence");
sample(2000,1000);sample(2000,1000);sample(2000,1000);expect(SYSTEM_ALARM,1,"PASS smoke alarm");
press();expect(SYSTEM_ALARM,1,"PASS unsafe reset blocked");
sample(1000,1000);expect(SYSTEM_ALARM,1,"PASS alarm latch");press();expect(SYSTEM_NORMAL,0,"PASS safe reset");
sample(1000,2500);sample(1000,2500);sample(1000,2500);expect(SYSTEM_ALARM,1,"PASS temperature alarm");
sample(ADC_INVALID_VALUE,1000);expect(SYSTEM_FAULT,1,"PASS invalid ADC");press();expect(SYSTEM_FAULT,1,"PASS invalid reset blocked");
sample(1000,1000);press();expect(SYSTEM_NORMAL,0,"PASS fault reset");
sample(1000,4096);expect(SYSTEM_FAULT,1,"PASS out of range");
return 0;}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.c'; p.write_text(code); exe=Path(d)/('test.exe' if os.name=='nt' else 'test'); subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Werror',str(p),'-o',str(exe)],check=True); subprocess.run([str(exe)],check=True)
