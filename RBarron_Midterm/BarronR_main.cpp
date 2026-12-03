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

// must put function up here to let compiler know it exisist
void estimateColor(float red, float green, float blue);

// identification number as defined in the data sheet
#define ID (uint8_t)(0x92)

// number to determine how far up the duty cycle array the
// producer should go for determining brightnes
#define DUTY_CYCLE_NUM 101

struct RedGreenBlue {

    int red;
    int green;
    int blue;
};

struct Swatch {

    const char *name;
    int red;
    int green;
    int blue;
};

// queue with 10 spaces
Queue<RedGreenBlue, 30> queue1; // for averaging values

// memory pool with 10 spaces for averaging values
MemoryPool<RedGreenBlue, 30> mempool1;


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

// event flag so that the sensor will run for a short time and then
// the average will display for a short time. The sensor will collect data
// and then the will stop collecting data and then RGB will light up for a short time
// and then the sensor will go start again and so on. Ensures PWM and sensor collecint
// don't happen at the same time
EventFlags sensor_average_mode;


#define COLORIMETRY_DONE 0x01
#define MEASURING 0x01
#define AVERAGING 0X02

USBSerial serial;

PwmOut red_led(P0_24);
PwmOut green_led(P0_16);
PwmOut blue_led(P0_6);

#define LED_OFF 1.0f
#define LED_ON 0.8f // 20% brightness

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

    serial.printf("In colorimetry\r\n");

    // used for writing/reading commands and obtaining values from registers
    char cmd_colorimetry[1];

    int success = 0;

    while(success != 1) {

        cmd_colorimetry[0] = ID;

        // used to check if ACK was received
        int check = 0;

        cmd_colorimetry[0] = ID;

        if (i2c.write(addr8_write, cmd_colorimetry, 1, true) == 0) {
        
            if (i2c.read(addr8_read, cmd_colorimetry, 1) == 0) {

                serial.printf("ID number: %d\r\n", cmd_colorimetry[0]);

                success = 1;
            }
        }

        if(success != 1) {
            serial.printf("Handshake did not occur\r\n");

            ThisThread::sleep_for(50ms);

        }      
    
    }

    colorimetry_flags.set(COLORIMETRY_DONE);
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

    serial.printf("In thread\r\n");

    // used for the memorypool/queue to ensure only
    // 10 slots get filled up
    int measurement_count = 0;

    // register addresses: clear, red, green, blue
    char low_regs[4]  = {low_clear, low_red, low_green, low_blue};
    char high_regs[4] = {high_clear, high_red, high_green, high_blue};

    while (true) {

        sensor_average_mode.wait_any(MEASURING, osWaitForever, false);

        // clear, red, green, blue
        int colors[4] = {0, 0, 0, 0}; 
        int colors_read = 0;

        for (int i = 0; i < 4; i++) {

            char cmd;
            char low = 0;
            char high = 0;

            // low registers
            cmd = low_regs[i];

            if (i2c.write(addr8_write, &cmd, 1, true) != 0) {
                break;
            }
            if (i2c.read(addr8_read, &low, 1) != 0) {
                break;
            }

            // high registers
            cmd = high_regs[i];

            if (i2c.write(addr8_write, &cmd, 1, true) != 0) {
                break;
            }
            if (i2c.read(addr8_read, &high, 1) != 0) {
                break;
            }

            // combine the values together and store it into an array
            colors[i] = ((uint8_t)high << 8) | (uint8_t)low;

            // go to next color
            colors_read++;
        }

        if(colors_read == 4) {

            serial.printf("Clear: %d Red: %d Green: %d Blue: %d\r\n", colors[0], colors[1], colors[2], colors[3]);
        
            // pointers so we can get blocks on the memorypool to put the values
            RedGreenBlue *rgb_ptr = mempool1.try_alloc();

            // make sure that the pointers actually point to spots on the memorypool
            if(rgb_ptr != nullptr) {

                // store each of the colors into memory
                (*rgb_ptr).red = colors[1];
                (*rgb_ptr).green = colors[2];
                (*rgb_ptr).blue = colors[3];

                // put each of the pointers on the queue
                if(queue1.try_put(rgb_ptr)) {
                    measurement_count = measurement_count + 1;
                }

                // when the values point to nullptr/when the memorypool is filled up
                else {
                    mempool1.free(rgb_ptr);
                }

            }

        }

        else {
            serial.printf("Did not read values\r\n");
            i2c.stop();
            ThisThread::sleep_for(10ms);
        }

        // wait until we get 10 measurements and then switch over to the
        // averaging thread to dimly light LED
        if(measurement_count >= 10) {

            measurement_count = 0;
            sensor_average_mode.clear(MEASURING);
            sensor_average_mode.set(AVERAGING);

        }

        // thread must run every 100ms or faster
        ThisThread::sleep_for(100ms);

    }


}


void averageValues() {

    // wait until colorimetry is done
    // false bcuz all threads needs to be ready
    colorimetry_flags.wait_any(COLORIMETRY_DONE, osWaitForever, false);

    while(true) {

        // wait until measuring is done
        sensor_average_mode.wait_any(AVERAGING, osWaitForever, false);

        // used for calculating the average RGB values
        int red_add = 0;
        int green_add = 0;
        int blue_add = 0;
        int total = 0;

        RedGreenBlue *rgb_ptr;

        for(int i = 0; i < 10; i++) {

            if(queue1.try_get_for(100ms, &rgb_ptr)) {

                // add all the RGB values
                red_add = red_add + (*rgb_ptr).red;
                green_add = green_add + (*rgb_ptr).green;
                blue_add = blue_add + (*rgb_ptr).blue;

                // free the memory
                mempool1.free(rgb_ptr);

                total = total + 1;

            }
        }

        if(total == 10) {

            // calculate the average RGB values
            float red_average = red_add / 10.0f;
            float green_average = green_add / 10.0f;
            float blue_average = blue_add / 10.0f;

            // calculate the fractions of everything
            int red_whole = (int)red_average;
            int red_frac = (int)((red_average - red_whole) * 100);

            int green_whole = (int)green_average;
            int green_frac = (int)((green_average - green_whole) * 100);

            int blue_whole = (int)blue_average;
            int blue_frac = (int)((blue_average - blue_whole) * 100);

            serial.printf("Red average: %d.%02d\r\n", red_whole, red_frac);
            serial.printf("Green average: %d.%02d\r\n", green_whole, green_frac);
            serial.printf("Blue average: %d.%02d\r\n", blue_whole, blue_frac);

            // only do pwm for the color with the highest average
            // if red is the highest
            if (red_average >= green_average && red_average >= blue_average) {
                red_led.write(LED_ON);
            }

            // if green is the highest
            else if (green_average >= red_average && green_average >= blue_average) {
                green_led.write(LED_ON);
            }

            // if blue is the highest
            else {
                blue_led.write(LED_ON);
            }

            // print out the estimated color based off of the averages
            estimateColor(red_average, green_average, blue_average);

        }

        sensor_average_mode.clear(AVERAGING);
        ThisThread::sleep_for(3s); // leave the average up for 3s before collecting data again
        
        // turn all the LEDs off
        red_led.write(LED_OFF);
        green_led.write(LED_OFF);
        blue_led.write(LED_OFF);
        
        sensor_average_mode.set(MEASURING);

    }

}


void estimateColor(float red, float green, float blue) {

    // struct Swatch array of calibrated swatches from the swatches
    // given to me (I just held up the sensor to my computer)
    Swatch swatches[6] = {
        {"Red", 106, 12, 18},
        {"Green", 17, 60, 21},
        {"Blue", 1, 13, 41},
        {"Orange", 83, 23, 19},
        {"Yellow", 147, 112, 55},
        {"Pink", 110, 26, 63}
    };

    // add all the colors
    float sum = red + green + blue;

    // each color's percentage of 1000 to make them all even
    // and to estimate the color
    int r = (int)(red * 1000 / sum);
    int g = (int)(green * 1000 / sum);
    int b = (int)(blue * 1000 / sum);

    // closest color based off of the readings
    int best = 0;
 
    // make the distance really large so any of the color
    // distances will beat this one
    int best_distance = 99999999999999;

    // go through each of the swatches I already calibrated and then
    // test each of the currently calibrated averaged values
    for (int i = 0; i < 6; i++) {

        // add the swatch's calibrated values from the swatch struct
        int swatch_sum = swatches[i].red + swatches[i].green + swatches[i].blue;
        
        // calculate how close the currently calibrated values are
        // from the values in the swatch struct
        // get the already calibrated swatches on the to be near the
        // same values as the currently measured RGB values to ensure
        // the distance is similar to get a good estimate
        int distance_red = r - (swatches[i].red * 1000 / swatch_sum);
        int distance_green = g - (swatches[i].green * 1000 / swatch_sum);
        int distance_blue = b - (swatches[i].blue * 1000 / swatch_sum);

        // ensure that all the distances are positive so we can add them up
        // and nothing will cancel each other out
        if (distance_red < 0) distance_red = distance_red * -1;
        if (distance_green < 0) distance_green = distance_green * -1;
        if (distance_blue < 0) distance_blue = distance_blue * -1;

        // add up the distance from each of the swatches to see
        // which of the current colors being measured has the
        // smallest distance from the swatch struct
        // this will let us know roughly what color is currently being meausred
        int distance = distance_red + distance_green + distance_blue;

        // the shortest distance is the best estimate
        if (distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }

    // print out the name with the best distance ratio
    serial.printf("Estimated color: %s\r\n", swatches[best].name);
}


// main() runs in its own thread in the OS
int main() {

    DigitalOut sensor_power(P0_22, 1);   // pin name may differ in your Mbed target
    DigitalOut i2c_pullup(P1_0, 0); // turn on pull up pins
    ThisThread::sleep_for(100ms); // give sensor time to power up
    i2c_pullup = 1; // turn the pull ups on
    ThisThread::sleep_for(100ms); // let it boot up

    red_led.period_us(500);
    green_led.period_us(500);
    blue_led.period_us(500);

    red_led.write(LED_OFF);
    green_led.write(LED_OFF);
    blue_led.write(LED_OFF);

    handshake.start(colorimetry);
    
    char atime[2] = {0x81, 0xDB};   // ~100 ms integration
    i2c.write(addr8_write, atime, 2);

    // enable the sensor to start reading RGB values
    char enable[2];

    enable[0] = ENABLE; // enable register
    enable[1] = PEN; // power enable

    // now the getValues can start bcuz the reading is powered on
    i2c.write(addr8_write, enable, 2);

    sensor_average_mode.set(MEASURING);

    measurements.start(getValues);

    average.start(averageValues);
    
    while (true) {
        ThisThread::sleep_for(100s);
    }

}