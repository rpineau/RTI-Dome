//
// Firmware configuration
// Copyright © 2025 Rodolphe Pineau. All rights reserved.
//
#ifndef __R_CONFIG__
#define __R_CONFIG__
#include <Preferences.h>
#include <nvs_flash.h>
#include "time.h"
// #define DEBUG   // enable debug to serial port defined as DebugPort
// #define DEBUG_TO_COMPUTER // send all debug to usb serial instead of 3 pin serial debug.
// #define MOTION_LOG	// log all call to a motion function
#ifdef DEBUG
#pragma message "Debug messages enabled"
#ifndef DEBUG_TO_COMPUTER
#define DebugPort Serial1    //  Rx2,Tx2 =  Serial1
#endif
#define DBPrint(x) if(DebugPort) DebugPort.print(x)
#define DBPrintln(x) if(DebugPort) DebugPort.println(x)
#define DBPrintHex(x) if(DebugPort) DebugPort.print(x, HEX)
#else
#pragma message "Debug messages disabled"
#define DBPrint(x)
#define DBPrintln(x)
#define DBPrintHex(x)
#endif // DEBUG

#define VERSION "3.001"

// if uncommented, USE_WIFI will enable all code related to the shutter over WiFi.
// This is useful for people who only want to automate the rotation.
#define USE_WIFI

#define Computer Serial     // USB = Serial
#ifdef DEBUG
#ifdef DEBUG_TO_COMPUTER
#define DebugPort Serial
#endif
#endif
//
// ESP32 dev boards
//
// input
#define HOME_PIN            15  // Also used for Shutter open status
#define SPARE_OPENED_PIN 	33	// Digital Input, shutter open limit swith, not used on rotator board, spare input.
#define BUTTON_CCW          27 // Digital Input
#define BUTTON_CW           14 // Digital Input
#define CONDITION_SENSOR_PIN     25  // Digital Input from RG11 and other similar devices
#define SPARE1				34	 // no pull-up on this input pin
#define SPARE2				26
// ouput
#define STEPPER_ENABLE_PIN  13  // Digital Output
#define DIRECTION_PIN        2  // Digital Output
#define STEP_PIN            32  // Digital Output
// 100k to ground on GPIO 12, and 100k to 3.3V on GPIO 0
#define SPARE_OUT1			 0
#define SPARE_OUT2			12

#define MOVE_NEGATIVE       -1
#define MOVE_NONE            0
#define MOVE_POSITIVE        1

// #define M_ENABLE    HIGH
// #define M_DISABLE   LOW
#define M_ENABLE    LOW
#define M_DISABLE   HIGH

// A4988
//#define M_ENABLE    LOW
//#define M_DISABLE   HIGH

#define MAX_SPEED           8000
#define ACCELERATION        7000

#define DELAY_WIFI			10

/*
Micro-steps per rotation with a 200 step per rotation stepper and 15.3:1 gearbox
	NexDome 2m      : 440640
	Explora-Dome 8' : 479800
*/

#define STEPS_DEFAULT       440640

#define ETHERNET_CS     5
#define ETHERNET_INT	-1
#define ETHERNET_RESET  4
#define CMD_SERVER_PORT 2323

// network interfaces
#include <ETH.h>
#include <Network.h>
#define domeEthernet ETH

#define ETH_PHY_TYPE ETH_PHY_W5500
#define ETH_PHY_ADDR 1
#define ETH_PHY_CS   ETHERNET_CS
#define ETH_PHY_IRQ  -1
#define ETH_PHY_RST  ETHERNET_RESET

// SPI pins
#define ETH_SPI_SCK         SCK
#define ETH_SPI_MISO        MISO
#define ETH_SPI_MOSI        MOSI


#ifdef USE_WIFI
#define SHUTTER_PORT 2424
#define shutterWiFi WiFi
#endif

#define OTA_PORT	8080

bool bGlobalParked = false; // use to the run check doesn't continuously try to park


typedef struct IPCONFIG {
	bool            bUseDHCP;
	IPAddress       ip;
	IPAddress       dns;
	IPAddress       gateway;
	IPAddress       subnetMask;
} IPConfig;

#ifdef USE_WIFI
typedef struct WIFICONFIG {
	IPAddress       ip;
	String 			sSSID;
	String			sPassword;
} WIFIConfig;
#endif // USE_WIFI

typedef struct rotatorConfiguration {
	long            stepsPerRotation;
	long            acceleration;
	long            maxSpeed;
	bool            reversed;
	float           homeAzimuth;
	float           parkAzimuth;
	int             conditionsAction;
	IPConfig        ipConfig;
#ifdef USE_WIFI
	// Use WiFi instead of XBee
	WIFIConfig		wifiIpConfig;
#endif
} RotatorConfiguration;

typedef struct NTPCONFIG {
	IPAddress		ntpServer;
	String			tzInfo;
} NTPConfig;

String IpAddress2String(const IPAddress& ipAddress)
{
  return String(ipAddress[0]) + String(".") +
  		String(ipAddress[1]) + String(".") +
		String(ipAddress[2]) + String(".") +
		String(ipAddress[3]);
}


class controllerConfig {

public:
	controllerConfig();
	~controllerConfig();

	void		loadConfig();
	void		getIpConfig(IPConfig &config);

	bool		getDHCPFlag();
	void		setDHCPFlag(bool bUseDHCP);

	String	getIPAddress();
	void		setIPAddress(String ipAddress);

	String	getIPSubnetMask();
	void		setIPSubnetMask(String subnetMask);

	String	getIPGateway();
	void		setIPGateway(String ipGateway);


#ifdef USE_WIFI
	String	getSSID();
	void		setSSID(String sSSID);
	void		getWiFiConfig(WIFIConfig &config);
	void		setWifiDefault();
#endif // USE_WIFI

	void		resetNetworkToDefaults();

	// NTP
	void		setNtpConfig(String serverIP, String timeZoneInfo);
	String	getNtpServer();
	void		setNtpServer(String NtpSrverIP);
	String	getTZ();
	void		setTZ(String sTZ);

	void		resetAlltoDefault();

private:
	Preferences m_preferences;
	IPConfig m_ipConfig;
	WIFIConfig m_WiFiConfig;
	NTPConfig m_ntpServerConfig;
};

controllerConfig *globalConfig;


controllerConfig::controllerConfig()
{

}

controllerConfig::~controllerConfig()
{

}

void controllerConfig::loadConfig()
{
	bool nvsInitDone = false;
	DBPrintln("RotatorClass::LoadConfig");

	m_preferences.begin("RTI_Dome", false);
	nvsInitDone = m_preferences.isKey("nvsInit");
	if(!nvsInitDone) {
		DBPrintln("Initializing NVS");
		m_preferences.end();
		nvs_flash_erase();
		nvs_flash_init();
		m_preferences.begin("RTI_Dome", false);
		m_preferences.putBool("nvsInit", true);
	}
	m_ipConfig.bUseDHCP = m_preferences.getBool("bUseDHCP", true);
	m_ipConfig.ip.fromString(m_preferences.getString("ip","192.168.1.9"));
	m_ipConfig.dns.fromString(m_preferences.getString("dns","1.1.1.1"));
	m_ipConfig.gateway.fromString(m_preferences.getString("gateway","192.168.1.1"));
	m_ipConfig.subnetMask.fromString(m_preferences.getString("subnetMask","255.255.255.0"));
#ifdef USE_WIFI
	m_WiFiConfig.ip.fromString(m_preferences.getString("wifi_ip","172.31.255.1"));
	m_WiFiConfig.sSSID = m_preferences.getString("AP_SSID", "RTIShutter");
	m_WiFiConfig.sPassword = m_preferences.getString("AP_Password", "RTIShutter");
#endif // USE_WIFI

	DBPrintln("ipConfig.bUseDHCP : " + String(m_ipConfig.bUseDHCP?"Yes":"No"));
	DBPrintln("ipConfig.ip       : " + IpAddress2String(m_ipConfig.ip));
	DBPrintln("ipConfig.dns      : " + IpAddress2String(m_ipConfig.dns));
	DBPrintln("ipConfig.gateway  : " + IpAddress2String(m_ipConfig.gateway));
	DBPrintln("ipConfig.subnet   : " + IpAddress2String(m_ipConfig.subnetMask));
#ifdef USE_WIFI
	DBPrintln("wifiIpConfig.ip        : " + IpAddress2String(m_WiFiConfig.ip));
	DBPrintln("wifiIpConfig.sSSID     : " + m_WiFiConfig.sSSID);
	DBPrintln("wifiIpConfig.sPassword : " + m_WiFiConfig.sPassword);
#endif
	// load NTP config
	m_ntpServerConfig.ntpServer.fromString(m_preferences.getString("ntpserver","0.0.0.0")); // Set it t 0.0.0.0 to be able to detect it's not set.
	m_ntpServerConfig.tzInfo = m_preferences.getString("tzInfo", "GMT0");

	m_preferences.end();
}

void controllerConfig::getIpConfig(IPConfig &config)
{
	config.bUseDHCP =m_ipConfig.bUseDHCP;
	config.ip =m_ipConfig.ip;
	config.dns =m_ipConfig.dns;
	config.gateway =m_ipConfig.gateway;
	config.subnetMask =m_ipConfig.subnetMask;
}

bool controllerConfig::getDHCPFlag()
{
	return m_ipConfig.bUseDHCP;
}

void controllerConfig::setDHCPFlag(bool bUseDHCP)
{
	m_ipConfig.bUseDHCP = bUseDHCP;
	DBPrintln("New bUseDHCP : " + bUseDHCP?"Yes":"No");
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putBool("bUseDHCP", bUseDHCP);
	m_preferences.end();
}

String controllerConfig::getIPAddress()
{
	return IpAddress2String(m_ipConfig.ip);
}

void controllerConfig::setIPAddress(String ipAddress)
{
	m_ipConfig.ip.fromString(ipAddress);
	DBPrintln("New IP : " + ipAddress);
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putString("ip", ipAddress);
	m_preferences.end();
}

String controllerConfig::getIPSubnetMask()
{
	return IpAddress2String(m_ipConfig.subnetMask);
}

void controllerConfig::setIPSubnetMask(String subnetMask)
{
	m_ipConfig.subnetMask.fromString(subnetMask);
	DBPrintln("New subnet mask : " + subnetMask);
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putString("subnetMask", subnetMask);
	m_preferences.end();
}

String controllerConfig::getIPGateway()
{
	return IpAddress2String(m_ipConfig.gateway);

}

void controllerConfig::setIPGateway(String ipGateway)
{
	m_ipConfig.gateway.fromString(ipGateway);
	DBPrintln("New gateway : " + ipGateway);
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putString("gateway", ipGateway);
	m_preferences.end();
}

#ifdef USE_WIFI

String controllerConfig::getSSID()
{
	return m_WiFiConfig.sSSID;
}

void controllerConfig::setSSID(String sSSID)
{
	m_WiFiConfig.sSSID = sSSID;
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putString("AP_SSID", sSSID);
	m_preferences.end();
}


void controllerConfig::getWiFiConfig(WIFIConfig &config)
{
	config.ip = m_WiFiConfig.ip;
	config.sSSID = m_WiFiConfig.sSSID;
	config.sPassword = m_WiFiConfig.sPassword;
}

void controllerConfig::setWifiDefault()
{
	DBPrintln("Resseting WiFi to default SSID and IP");

	m_WiFiConfig.ip.fromString("172.31.255.1");
	m_WiFiConfig.sSSID = "RTIShutter";
	m_WiFiConfig.sPassword = "RTIShutter";

	m_preferences.begin("RTI_Dome", false);
	m_preferences.putString("wifi_ip","172.31.255.1");
	m_preferences.putString("AP_SSID","RTIShutter");
	m_preferences.putString("AP_Password","RTIShutter");
	m_preferences.end();
}
#endif


void controllerConfig::resetNetworkToDefaults()
{
	m_preferences.begin("RTI_Dome", false);
	m_preferences.remove("bUseDHCP");
	m_preferences.remove("ip");
	m_preferences.remove("subnetMask");
	m_preferences.remove("gateway");
	m_preferences.remove("dns");

#ifdef USE_WIFI
	m_preferences.remove("wifi_ip");
	m_preferences.remove("AP_SSID");
	m_preferences.remove("AP_Password");
#endif
	m_preferences.end();

	// reload defaults
	m_preferences.begin("RTI_Dome", false);
	m_ipConfig.bUseDHCP = m_preferences.getBool("bUseDHCP", true);
	m_ipConfig.ip.fromString(m_preferences.getString("ip","192.168.1.9"));
	m_ipConfig.dns.fromString(m_preferences.getString("dns","192.168.1.1"));
	m_ipConfig.gateway.fromString(m_preferences.getString("gateway","1.1.1.1"));
	m_ipConfig.subnetMask.fromString(m_preferences.getString("subnetMask","255.255.255.0"));
#ifdef USE_WIFI
	m_WiFiConfig.ip.fromString(m_preferences.getString("wifi_ip","172.31.255.1"));
	m_WiFiConfig.sSSID = m_preferences.getString("AP_SSID", "RTIShutter");
	m_WiFiConfig.sPassword = m_preferences.getString("AP_Password", "RTIShutter");
#endif // USE_WIFI
	m_preferences.end();
}


void controllerConfig::setNtpConfig(String serverIP, String timeZoneInfo)
{
	Preferences 	preferences;
	preferences.begin("RTI_Dome", false);

	m_ntpServerConfig.ntpServer.fromString(serverIP);
	m_ntpServerConfig.tzInfo = timeZoneInfo;
	DBPrintln("New NTP serverIP address : " + IpAddress2String(m_ntpServerConfig.ntpServer));
	DBPrintln("New NTP timezone : " + m_ntpServerConfig.tzInfo);
	preferences.putString("ntpserver", IpAddress2String(m_ntpServerConfig.ntpServer));
	preferences.putString("tzInfo", m_ntpServerConfig.tzInfo );

	preferences.end();
}

String controllerConfig::getNtpServer()
{
	return (IpAddress2String(m_ntpServerConfig.ntpServer));
}

void controllerConfig::setNtpServer(String NtpSrverIP)
{

}

String controllerConfig::getTZ()
{
	return (m_ntpServerConfig.tzInfo);
}

void controllerConfig::setTZ(String sTZ)
{

}

void controllerConfig::resetAlltoDefault()
{
	DBPrintln("Resetting do factory defaults");
	DBPrintln("Initializing NVS");
	nvs_flash_erase();
	nvs_flash_init();
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putBool("nvsInit", true);
	m_preferences.end();
	ESP.restart();
}

#endif