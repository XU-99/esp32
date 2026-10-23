#ifndef _DISPLAY_EPD_W21_SPI_
#define _DISPLAY_EPD_W21_SPI_
#include "Arduino.h"
#define waveshare 1 //微雪驱动板
#define goodisplay 0 //佳显驱动板

#define driveboard waveshare //填使用的驱动板 waveshare/goodisplay


#if driveboard 
//IO settings
#define isEPD_W21_BUSY digitalRead(25)  //BUSY
#define EPD_W21_RST_0 digitalWrite(26,LOW)  //RES
#define EPD_W21_RST_1 digitalWrite(26,HIGH)
#define EPD_W21_DC_0  digitalWrite(27,LOW) //DC
#define EPD_W21_DC_1  digitalWrite(27,HIGH)
#define EPD_W21_CS_0 digitalWrite(15,LOW) //CS
#define EPD_W21_CS_1 digitalWrite(15,HIGH)
#else
//IO settings
//SCK--GPIO23(MOSI)
//SDIN---GPIO18(SCLK)
#define isEPD_W21_BUSY digitalRead(A14)  //BUSY
#define EPD_W21_RST_0 digitalWrite(A15,LOW)  //RES
#define EPD_W21_RST_1 digitalWrite(A15,HIGH)
#define EPD_W21_DC_0  digitalWrite(A16,LOW) //DC
#define EPD_W21_DC_1  digitalWrite(A16,HIGH)
#define EPD_W21_CS_0 digitalWrite(A17,LOW) //CS
#define EPD_W21_CS_1 digitalWrite(A17,HIGH)
#endif

void SPI_Write(unsigned char value);
void EPD_W21_WriteDATA(unsigned char datas);
void EPD_W21_WriteCMD(unsigned char command);


#endif 