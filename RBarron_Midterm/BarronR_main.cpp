/*
Ronan Barron
10/20 Midterm

See very bottom for details on how I would complete parts that I did 
not finish in the lab time

*/


#include "mbed.h"
#include "USBSerial.h"
#include "RBarron_binaryutils.hpp"
#include "math.h"

#define SET (uint32_t *)(0x50000508)
#define CLEAR (uint32_t *)(0x5000050C)
#define DIRSET (uint32_t *)(0x50000518)
#define GREEN (uint8_t)16
#define BLUE (uint8_t)6
#define RED (uint8_t)24

// define SET and DIRSET for Port 1
#define PORT1 (uint32_t *)(0x50000300)
#define SET_PORT1 (uint32_t *)(0x50000808)
#define DIRSET_PORT1 (uint32_t *)(0x50000818)

// PIN0 as related to port 1 (pin 0 uses the offset of port 1)
#define PIN0 (uint8_t)0

// zero is used for commands within for reading/writing
#define ZERO (uint8_t)(0x00)

// identification number as defined in the data sheet
#define ID (uint8_t)(0x92)

// number to determine how far up the duty cycle array the
// producer should go for determining brightnes
#define DUTY_CYCLE_NUM 101

// queue with 10 spaces
Queue<int, 30> queue1; // for averaging values

// memory pool with 10 spaces for averaging values
MemoryPool<int, 30> mempool1;


// address for reading in RGBC
#define low_clear (uint8_t)(0x94)
#define high_clear (uint8_t)(0x95)
#define low_red (uint8_t)(0x96)
#define high_red (uint8_t)(0x97)
#define low_green (uint8_t)(0x98)
#define high_green (uint8_t)(0x99)
#define low_blue (uint8_t)(0x9A)
#define high_blue (uint8_t)(0x9B)

// event flag for ensuring colorimetry runs 
EventFlags colorimetry_flags;

#define COLORIMETRY_DONE 0x01

USBSerial serial;

// 7 bit address for the proximity sensor
const int addr7 = 0x39;

// shift 7 bit address
// shifting to the left allows for reading and writing operations
// 0 as the last bit means it writes
const int addr8_write = 0x39 << 1;

// 1 as the last bit means it reads
const int addr8_read = addr8_write + 0x1;

// SDA (P0_14) and SCL (P0_15) pin numbers
I2C i2c(P0_14, P0_15);

// The enable register 0x80 is used for turning the power on/off
// must write 0x3 to it to turn it on into collecting data mode tho
#define ENABLE (uint8_t)(0x80)
#define PEN (uint8_t)(0x3)


// used for ID of sensor
Thread handshake;

// used for getting measurements every 100ms
Thread measurements;

// used for averaging the 10 color measurements
Thread average;



// there is no pin for voltage on the pinout so I am assuming that the fact that the sensor
// is plugged into my computer means it is receiving 3V already??
// this thread is used to verify that I am connecting to the correct sensor
// 171 is the ID number and 171 prints out successfully LETS GOOO
// ok i am testing it at the end of this lab and it doesn't work anymore
// i literally don't know how this is even possible. i did not alter this thread at all
// 
void colorimetry() {

    while(true) {

        serial.printf("In colorimetry\r\n");        

        // used to check if ACK was received
        int check = 0;

        // used for writing/reading commands and obtaining values from registers
        char cmd_colorimetry[1];

        cmd_colorimetry[0] = ID;

        serial.printf("Before handshake read\r\n");


        if (i2c.write(addr8_write, cmd_colorimetry, 1) == 0) {

            check = 2;
            //serial.printf("Value of check: %d\r\n", check);
        }
        
        if (i2c.read(addr8_read, cmd_colorimetry, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);

            serial.printf("ID number: %d\r\n", cmd_colorimetry[0]);

        }

        colorimetry_flags.set(COLORIMETRY_DONE);

        serial.printf("After handshake read\r\n");        



        ThisThread::sleep_for(100s);
    
    }
}


// PART 2: every 100ms or faster obtain RGBC values
// For some reason it doesn't read values all the time
// I jus don't understand why it's not reading color values
// when i use i2c read commands. Not sure I have to execute some write command before
// reading all the value but I have ben scouring for information
// on reading color data from the sensor on the data sheet and nothing
// point me in the right direction. I know pages 12 and 13 like the back of my hand
void getValues() {

    // wait until colorimetry is done
    // false bcuz all threads needs to be ready
    colorimetry_flags.wait_any(COLORIMETRY_DONE, osWaitForever, false);

    // used for the memorypool/queue to ensure only
    // 10 slots get filled up
    int measurement_count = 0;

    while (true) {

        serial.printf("In thread\r\n");
    
        int check = 0;

        char cmd_low[1];
        char cmd_high[1];

        int clear_value = 0;
        int red_value = 0;
        int green_value = 0;
        int blue_value = 0;

        //read in the colors
        cmd_low[0] = low_clear;

        if (i2c.write(addr8_write, cmd_low, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_low, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            //serial.printf("Value of cmd[0]: %d\r\n", cmd[0]);

        }


        cmd_high[0] = high_clear;    

        if (i2c.write(addr8_write, cmd_high, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_high, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            clear_value = (cmd_high[0] << 8) | (cmd_low[0]);

        }


        cmd_low[0] = low_red;

        if (i2c.write(addr8_write, cmd_low, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_low, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            //serial.printf("Value of cmd[2]: %d\r\n", cmd[0]);

        }


        cmd_high[0] = high_red;

        if (i2c.write(addr8_write, cmd_high, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_high, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            red_value = (cmd_high[0] << 8) | (cmd_low[0]);
            serial.printf("red value: %d\r\n", red_value);


        }


        cmd_low[0] = low_green;

        if (i2c.write(addr8_write, cmd_low, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_low, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            //serial.printf("Value of cmd[4]: %d\r\n", cmd[0]);

        }


        cmd_high[0] = high_green;

        if (i2c.write(addr8_write, cmd_high, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_high, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            green_value = (cmd_high[0] << 8) | (cmd_low[0]);
            serial.printf("green value: %d\r\n", green_value);

        }


        cmd_low[0] = low_blue;

        if (i2c.write(addr8_write, cmd_low, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_low, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            //serial.printf("Value of cmd[6]: %d\r\n", cmd[0]);

        }


        cmd_high[0] = high_blue;

        if (i2c.write(addr8_write, cmd_high, 1) == 0) {

            check = 3;
            //serial.printf("Value of check: %d\r\n", check);
        
        }

    
        if (i2c.read(addr8_read, cmd_high, 1) == 0) {

            check = 4;
            //serial.printf("Value of check: %d\r\n", check);

            blue_value = (cmd_high[0] << 8) | (cmd_low[0]);
            serial.printf("blue value: %d\r\n", blue_value);

        }

        // pointers so we can get blocks on the memorypool to put the values
        int *red_ptr = mempool1.try_alloc();
        int *green_ptr = mempool1.try_alloc();
        int *blue_ptr = mempool1.try_alloc();

        // make sure that the pointers actually point to spots on the memorypool
        if((red_ptr != nullptr) && (green_ptr != nullptr) && (blue_ptr != nullptr)) {

            // put the values onto the memorypool
            *red_ptr = red_value;
            *green_ptr = green_value;
            *blue_ptr = blue_value;

            // put each of the pointers on the queue
            queue1.try_put(red_ptr);
            queue1.try_put(green_ptr);
            queue1.try_put(blue_ptr);

            measurement_count = measurement_count + 1;

        }

        // when the values point to nullptr/when the memorypool is filled up
        else {

            mempool1.free(red_ptr);
            mempool1.free(green_ptr);
            mempool1.free(blue_ptr);

        }

        // thread must run every 100ms or faster
        ThisThread::sleep_for(100ms);

    }


}


void averageValues() {

    // wait until colorimetry is done
    // false bcuz all threads needs to be ready
    colorimetry_flags.wait_any(COLORIMETRY_DONE, osWaitForever, false);

    // used for calculating the average RGB values
    int red_add = 0;
    int green_add = 0;
    int blue_add = 0;

    // used to determine when 10 values have been read
    int count = 0;

    int *red_ptr;
    int *green_ptr;
    int *blue_ptr;

    while (count < 10) {

        if((queue1.try_get_for(100ms, &red_ptr)) && (queue1.try_get_for(100ms, &green_ptr)) && (queue1.try_get_for(100ms, &blue_ptr))) {

            // add all the RGB values
            red_add = red_add + (*red_ptr);
            green_add = green_add + (*green_ptr);
            blue_add = blue_add + (*blue_ptr);

            // free the memory
            mempool1.free(red_ptr);
            mempool1.free(green_ptr);
            mempool1.free(blue_ptr);

            count = count + 1;

        }

        int red_average = red_add / 10;
        int green_average = green_add / 10;
        int blue_average = blue_add / 10;

        serial.printf("Red average: %d\r\n", red_average);
        serial.printf("Green average: %d\r\n", green_average);
        serial.printf("Blue average: %d\r\n", blue_average);
    }
}


// main() runs in its own thread in the OS
int main() {
    // set all the bits so they are turned off
    setbit(SET, GREEN);
    setbit(SET, BLUE);
    setbit(SET, RED);

    // set the direction of all the colors
    setbit(DIRSET, GREEN);
    setbit(DIRSET, BLUE);
    setbit(DIRSET, RED);

    // set pull up for PIN0
    setbit(DIRSET_PORT1, PIN0);
    setbit(SET_PORT1, PIN0);

    ThisThread::sleep_for(1s);

    handshake.start(colorimetry);

    ThisThread::sleep_for(1s);

    // enable the sensor to start reading RGB values
    char enable[2];

    enable[0] = ENABLE; // enable register
    enable[1] = PEN; // power enable

    // now the getValues can start bcuz the reading is powered on
    i2c.write(addr8_write, enable, 2);

    ThisThread::sleep_for(1s);

    measurements.start(getValues);


    // wait 3 seconds so all 30 RGB values can be put on the queue
    // before we calculaye the average value
    ThisThread::sleep_for(3s);

    average.start(averageValues);
    
    while (true) {
        ThisThread::sleep_for(100s);
    }

}