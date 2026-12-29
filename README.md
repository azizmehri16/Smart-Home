Design and Implementation of an IoT-Based Smart Home Automation and Security System

The project aims to design and develop an intelligent home automation system using an ESP32 microcontroller and Internet of Things (IoT) technologies. The system integrates multiple sensors and actuators to monitor the home environment, detect potential security threats, and remotely control household devices.

The ESP32 acts as the central controller, collecting data from different sensors, processing the information, and controlling connected devices according to predefined conditions.

The system includes several functionalities:
1. Environmental monitoring: A DHT22 sensor measures temperature and humidity inside the house.
2. Gas leakage detection: An MQ-2 gas sensor detects potentially dangerous gas concentrations and triggers an alarm when a predefined threshold is exceeded.
3. Security monitoring: An RFID RC522 module provides access control, while a servo motor operates the door-lock mechanism.
4. Motion detection: A PIR sensor detects movement inside the house.
5. Smart lighting: Users can remotely control the lights through the Blynk application, with the possibility of automatic lighting based on motion and ambient light conditions.
6. Automatic ventilation: A fan is activated when environmental conditions require ventilation.
7. Alert system: A buzzer and warning LED notify users of potentially dangerous situations.
The system communicates with the Blynk platform to provide a mobile interface where users can monitor sensor readings, check system statuses, and control connected devices remotely.
