//
// RTI-Zone Dome Rotator firmware.
//
//  Copyright © 2024 Rodolphe Pineau. All rights reserved.
//
//

#include <FastAccelStepper.h>
#include <nvs_flash.h>
#include "StopWatch.h"
#include "config.h"



enum HomeStatuses { NOT_AT_HOME, HOMED, ATHOME };
enum Seeks { NOT_MOVING,           // Not homing or calibrating
			MOVING_GOTO,
			HOMING_HOME,            // Homing
			HOMING_FINISH,          // found home
			HOMING_BACK_HOME,       //backing out to home Az
			CALIBRATION_MOVE_OFF,    // Ignore home until we've moved off while measuring the dome.
			CALIBRATION_STEP1,      // this is the mode until we hit the home sensor on the first pass
			CALIBRATION_MOVE_OFF2,   // we need to clear the home sensor again
			CALIBRATION_MEASURE     // Measuring dome until home hit again.
};

enum ConditionsActions {DO_NOTHING=0, HOME, PARK};
enum ConditionSensorStates {UNSAFE= 0, COND_SAFE, COND_UNKNOWN};

FastAccelStepperEngine engine = FastAccelStepperEngine();
FastAccelStepper *stepper = NULL;

#ifdef MOTION_LOG
const char *resetReasonName(esp_reset_reason_t r) {
	switch (r) {
		case ESP_RST_UNKNOWN:   return "ESP Reset Unknown";
		case ESP_RST_POWERON:   return "PowerOn";    //Power on or RST pin toggled
		case ESP_RST_EXT:       return "ExtPin";     //External pin - not applicable for ESP32
		case ESP_RST_SW:        return "Reboot";     //esp_restart()
		case ESP_RST_PANIC:     return "Crash";      //Exception/panic
		case ESP_RST_INT_WDT:   return "WDT_Int";    //Interrupt watchdog (software or hardware)
		case ESP_RST_TASK_WDT:  return "WDT_Task";   //Task watchdog
		case ESP_RST_WDT:       return "WDT_Other";  //Other watchdog
		case ESP_RST_DEEPSLEEP: return "Sleep";      //Reset after exiting deep sleep mode
		case ESP_RST_BROWNOUT:  return "BrownOut";   //Brownout reset (software or hardware)
		case ESP_RST_SDIO:      return "SDIO";       //Reset over SDIO
		default:                return "Reset:Unknown";
	}
}

struct MotionEvent {
    unsigned long ms;
    const char*   what;     // string literal, no allocation
    float         target;
};
#define MOTION_LOG_SIZE 16
MotionEvent motionLog[MOTION_LOG_SIZE];
volatile uint8_t motionLogIdx = 0;

void logMotion(const char* what, float target = 0.0f) {
    uint8_t i = motionLogIdx % MOTION_LOG_SIZE;
    motionLog[i] = { millis(), what, target };
    motionLogIdx++;
}
#endif

class RotatorClass
{

public:

	RotatorClass();

	// condition sensor methods
	bool		GetConditionsStatus();
	int			GetConditionsAction();
	void		SetConditionsAction(const int);
	void		conditionsInterrupt();

	// motor methods
	long        GetAcceleration();
	void        SetAcceleration(const long);

	long        GetMaxSpeed();
	void        SetMaxSpeed(const long);

	long        GetPosition();
	float		GetAzimuth();
	long        GetAzimuthToPosition(const float);
	void        SyncPosition(const float);
	void        GoToAzimuth(const float);

	bool        GetReversed();
	void        SetReversed(const bool reverseDirection);
	int         GetDirection();

	long        GetStepsPerRotation();
	void        SetStepsPerRotation(const long, bool bSave=true);

	void        restoreDefaultMotorSettings();

	float		GetAngularDistance(const float fromAngle, const float toAngle);

	// home and park methods
	float		GetHomeAzimuth();
	void        SetHomeAzimuth(const float);
	int         GetHomeStatus();

	float		GetParkAzimuth();
	void        SetParkAzimuth(const float);

	void		Park();
	void		unPark();

	int         GetSeekMode();

	// Homing and Calibration
	void        StartHoming();
	void        StartCalibrating();
	void        Calibrate();
	int			GetCalibrationState();
	// Movers
	void        MoveRelative(const long steps);
	void        Run();
	void        Stop();
	void        motorStop();
	void        motorMoveRelative(const long howFar);
	void        homeInterrupt();

	void		ButtonEastCheck();
	void		ButtonWestCheck();
	bool 		checkBoundaries(float dTargetAz, float dDomeAz, float dMargin);

private:
	RotatorConfiguration   m_Config;
	Preferences 	m_preferences;

	// Rotator
	bool            m_bWasRunning;
	bool            m_bisAtHome;
	volatile enum Seeks	m_seekMode = NOT_MOVING;
	bool            m_bSetToHomeAzimuth;
	bool            m_bDoStepsPerRotation;

	float           m_fStepsPerDegree;
	StopWatch       m_MoveOffUntilTimer;
	unsigned long   m_nMOVE_OFFUntilLapse = 2000;
	int             m_nMoveDirection;

	volatile long	m_nStepsAtHome = 0;
	volatile long	m_nHomePosEdgePass1 = 0;
	volatile long	m_nHomePosEdgePass2;
	volatile bool	m_HomeFound = false;

	// Utility
	void 			LoadConfig();
	volatile bool	m_bIsSafe = true;

	SemaphoreHandle_t m_mutex;
};



RotatorClass::RotatorClass()
{

	m_seekMode = NOT_MOVING;
	m_bWasRunning = false;
	m_bisAtHome = false;
	m_HomeFound = false;
	m_bSetToHomeAzimuth = false;
	m_bDoStepsPerRotation = false;
	m_nMoveDirection = MOVE_NONE;

	m_mutex = xSemaphoreCreateMutex();

	// input
	pinMode(HOME_PIN,							INPUT);
	pinMode(BUTTON_CCW,						INPUT);
	pinMode(BUTTON_CW,						INPUT);
	pinMode(CONDITION_SENSOR_PIN,	INPUT);
	pinMode(SPARE1,								INPUT);
	pinMode(SPARE2,								INPUT);

	// output
	pinMode(STEP_PIN,						OUTPUT);
	pinMode(DIRECTION_PIN,			OUTPUT);
	pinMode(STEPPER_ENABLE_PIN,	OUTPUT);
	pinMode(SPARE_OUT1,					OUTPUT);
	pinMode(SPARE_OUT2,					OUTPUT);

	LoadConfig();

	engine.init();
	stepper = engine.stepperConnectToPin(STEP_PIN);
	stepper->setDirectionPin(DIRECTION_PIN,(!m_Config.reversed));
	stepper->setEnablePin(STEPPER_ENABLE_PIN);
	stepper->setAutoEnable(true);
	stepper->setSpeedInHz(m_Config.maxSpeed);  //  steps/s
	stepper->setAcceleration(m_Config.acceleration);    //  steps/s²
	SetStepsPerRotation(m_Config.stepsPerRotation, false);


	if (digitalRead(CONDITION_SENSOR_PIN) == LOW) {
		m_bIsSafe = false;
	}
	else {
		m_bIsSafe = true;
	}

	if(digitalRead(HOME_PIN) == LOW) {
		// we're at the home position
		m_bisAtHome = true;
		SyncPosition(m_Config.homeAzimuth);
		DBPrintln("At home on startup");
	}
	else {
		//if not at home on power up, assume we're at the park position
		SyncPosition(m_Config.parkAzimuth);
		DBPrintln("At park on startup");
	}
	// reset all timers
	m_MoveOffUntilTimer.reset();
}


void IRAM_ATTR RotatorClass::homeInterrupt()
{
	long  nPos;

	nPos = stepper->getCurrentPosition(); // read position immediately

	switch(m_seekMode) {
		case HOMING_HOME: // stop and take note of where we are so we can reverse.
			m_nStepsAtHome = nPos;
			motorStop();
			m_HomeFound = true;
			break;

		case CALIBRATION_STEP1: // take note of the first edge
			m_nHomePosEdgePass1 = nPos;
			m_seekMode = CALIBRATION_MOVE_OFF2; // let's not be fooled by the double trigger
			m_MoveOffUntilTimer.reset();
			break;

		case CALIBRATION_MEASURE: // stop and take note of where we are so we can reverse.
			m_nStepsAtHome = nPos;
			m_nHomePosEdgePass2 = m_nStepsAtHome;
			motorStop();
			break;

		default: // resync
			// SyncPosition(m_Config.homeAzimuth); // THIS STOPS THE MOTOR :( Thanks AccelStepper :((
			break;
	}
}


void IRAM_ATTR RotatorClass::conditionsInterrupt()
{
	if (digitalRead(CONDITION_SENSOR_PIN) == LOW) {
		m_bIsSafe = false;
	}
	else
		m_bIsSafe = true;
}


void RotatorClass::LoadConfig()
{
	bool nvsInitDone = false;
	DBPrintln("RotatorClass::LoadConfig");

	m_preferences.begin("RTI_Dome", false);
	m_Config.stepsPerRotation = m_preferences.getLong("stepsPerRot",STEPS_DEFAULT);
	m_Config.acceleration = m_preferences.getLong("acceleration",ACCELERATION);
	m_Config.maxSpeed = m_preferences.getLong("maxSpeed",MAX_SPEED);
	m_Config.reversed = m_preferences.getBool("reversed", false);
	m_Config.homeAzimuth = m_preferences.getFloat("homeAzimuth", 0.0f);
	m_Config.parkAzimuth = m_preferences.getFloat("parkAzimuth", 0.0f);
	m_Config.conditionsAction = m_preferences.getInt("condAction", DO_NOTHING);

	DBPrintln("maxSpeed          : " + String(m_Config.maxSpeed));
	DBPrintln("acceleration      : " + String(m_Config.acceleration));
	DBPrintln("stepsPerRotation  : " + String(m_Config.stepsPerRotation));
	DBPrintln("reversed          : " + String(m_Config.reversed?"Yes":"No"));
	DBPrintln("homeAzimuth       : " + String(m_Config.homeAzimuth));
	DBPrintln("parkAzimuth       : " + String(m_Config.parkAzimuth));
	DBPrintln("conditionsAction  : " + String(m_Config.conditionsAction));
	m_preferences.end();
}

//
// conditions sensor methods
//
bool RotatorClass::GetConditionsStatus()
{
	if (digitalRead(CONDITION_SENSOR_PIN) == LOW) {
		m_bIsSafe = false;
	}
	else
		m_bIsSafe = true;

	return m_bIsSafe;
}

inline int RotatorClass::GetConditionsAction()
{
	return m_Config.conditionsAction;
}

inline void RotatorClass::SetConditionsAction(const int value)
{
	m_Config.conditionsAction = value;
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putInt("condAction", value);
	m_preferences.end();
}

//
// motor methods
//
long RotatorClass::GetAcceleration()
{
	return m_Config.acceleration;
}

void RotatorClass::SetAcceleration(const long newAccel)
{
	m_Config.acceleration = newAccel;

	stepper->setAcceleration(m_Config.acceleration);    //  steps/s²
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putLong("acceleration", newAccel);
	m_preferences.end();
}

long RotatorClass::GetMaxSpeed()
{
	return m_Config.maxSpeed;
}

void RotatorClass::SetMaxSpeed(const long newSpeed)
{
	m_Config.maxSpeed = newSpeed;
	stepper->setSpeedInHz(m_Config.maxSpeed);  //  steps/s
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putLong("maxSpeed", newSpeed);
	m_preferences.end();
}

long RotatorClass::GetPosition()
{
	/// Return change in steps relative to
	/// last sync position
	long position;
	position = stepper->getCurrentPosition();

	if (m_seekMode < CALIBRATION_MOVE_OFF) {
		while (position >= m_Config.stepsPerRotation)
			position -= m_Config.stepsPerRotation;

		while (position < 0)
			position += m_Config.stepsPerRotation;
	}

	return position;
}


float RotatorClass::GetAzimuth()
{
	float azimuth = 0.0f;
	long currentPosition = 0;

	currentPosition = GetPosition();
	azimuth = (float)currentPosition / (float)m_Config.stepsPerRotation * 360.0f;
	while(azimuth >= 360)
		azimuth-=360;

	return float(azimuth);
}

long RotatorClass::GetAzimuthToPosition(const float azimuth)
{
	long newPosition;

	newPosition = (float)m_Config.stepsPerRotation / 360.0f * azimuth;

	return newPosition;
}

void RotatorClass::SyncPosition(const float newAzimuth)
{
	long newPosition;

	newPosition = GetAzimuthToPosition(newAzimuth);
	stepper->setCurrentPosition(newPosition);
}

void RotatorClass::GoToAzimuth(const float newHeading)
{
	// Goto new target
	float currentHeading;
	float delta;
#ifdef MOTION_LOG
	logMotion(__func__,newHeading);
#endif
	if(xSemaphoreTake(m_mutex, portMAX_DELAY) == pdTRUE) {
		stepper->forceStop();  // cancel any in-progress move first
        // Wait until stepper has fully stopped
        while(stepper->isRunning()) {
            vTaskDelay(1 / portTICK_PERIOD_MS);
        }
		currentHeading = GetAzimuth();
		delta = GetAngularDistance(currentHeading, newHeading) *  m_fStepsPerDegree;
		DBPrintln("Moving to " + String(newHeading) + " , steps : " + String(lround(delta)));
		MoveRelative(lround(delta));
		m_seekMode = MOVING_GOTO;
		xSemaphoreGive(m_mutex);
	}
}

bool RotatorClass::GetReversed()
{
	return m_Config.reversed;
}

void RotatorClass::SetReversed(const bool isReversed)
{
	m_Config.reversed = isReversed;
	stepper->setDirectionPin(DIRECTION_PIN,(!m_Config.reversed));
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putBool("reversed", isReversed);
	m_preferences.end();
}

int RotatorClass::GetDirection()
{
	return m_nMoveDirection;
}

long RotatorClass::GetStepsPerRotation()
{
	return m_Config.stepsPerRotation;
}

void RotatorClass::SetStepsPerRotation(const long newCount, bool bSave)
{
	long foo;
	m_fStepsPerDegree = (float)newCount / 360.0f;
	m_Config.stepsPerRotation = newCount;
	if(bSave) {
		m_preferences.begin("RTI_Dome", false);
		m_preferences.putLong("stepsPerRot", newCount);
		m_preferences.end();
	}
}

void RotatorClass::restoreDefaultMotorSettings()
{
	SetMaxSpeed(MAX_SPEED);
	SetAcceleration(ACCELERATION);
	SetStepsPerRotation(STEPS_DEFAULT);
}

float RotatorClass::GetAngularDistance(const float fromAngle, const float toAngle)
{
	float delta;
	delta = toAngle - fromAngle;
	if (delta == 0.0)
		return 0; //  we are already there

	if (delta > 180.0f)
		delta -= 360.0f;

	if (delta < -180.0f)
		delta += 360.0f;

	return delta;
}

//
// home and park methods
//
float RotatorClass::GetHomeAzimuth()
{
	return m_Config.homeAzimuth;
}

void RotatorClass::SetHomeAzimuth(const float newHome)
{
	m_Config.homeAzimuth = newHome;
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putFloat("homeAzimuth", newHome);
	m_preferences.end();
}

int RotatorClass::GetHomeStatus()
{
	int status = NOT_AT_HOME;

	if(digitalRead(HOME_PIN) == LOW)
		m_bisAtHome = true;
	else
		m_bisAtHome = false;

	if (m_bisAtHome)
		status = ATHOME;
	return status;
}

float RotatorClass::GetParkAzimuth()
{
	return m_Config.parkAzimuth;
}

void RotatorClass::SetParkAzimuth(const float newPark)
{
	m_Config.parkAzimuth = newPark;
	m_preferences.begin("RTI_Dome", false);
	m_preferences.putFloat("parkAzimuth", newPark);
	m_preferences.end();
}

void RotatorClass::Park()
{
	GoToAzimuth(m_Config.parkAzimuth);
	bGlobalParked = true;
}

void unPark()
{
	bGlobalParked = false;
}

int RotatorClass::GetSeekMode()
{
	return m_seekMode;
}

//
// Homing and Calibration
//
void RotatorClass::StartHoming()
{
	long distance;

#ifdef MOTION_LOG
	logMotion(__func__);
#endif

	if(digitalRead(HOME_PIN) == LOW) {
		// we're at the home position
		m_bisAtHome = true;
		SyncPosition(m_Config.homeAzimuth);
		DBPrintln("Already at home");
		return;
	}
	if(xSemaphoreTake(m_mutex, portMAX_DELAY) == pdTRUE) {
		m_bisAtHome = false;
		m_HomeFound = false;
		// Always home in the same direction as we don't
		// know the width of the home magnet in steps.
		// We use edge interrupt to detect the left edge of the magnet as home.
		m_nMoveDirection = MOVE_POSITIVE;
		distance = (1073741823L   * m_nMoveDirection);
		MoveRelative(distance);
		m_seekMode = HOMING_HOME;
		xSemaphoreGive(m_mutex);
	}
}

void RotatorClass::StartCalibrating()
{
	stepper->setCurrentPosition(0);
	m_bDoStepsPerRotation = false;
	m_nHomePosEdgePass1 = 0;
	m_nHomePosEdgePass2 = 0;

	if(xSemaphoreTake(m_mutex, portMAX_DELAY) == pdTRUE) {
		if(m_bisAtHome) {
			m_MoveOffUntilTimer.reset();
			MoveRelative(-5000);
			m_seekMode = CALIBRATION_MOVE_OFF;
		}
		else {
			MoveRelative(1073741823L );
			m_seekMode = CALIBRATION_STEP1;
		}
		xSemaphoreGive(m_mutex);
	}
}

void RotatorClass::Calibrate()
{
	if (m_seekMode > HOMING_HOME) {
		switch (m_seekMode) {
			case(CALIBRATION_MOVE_OFF):
				if(m_MoveOffUntilTimer.elapsed() <= m_nMOVE_OFFUntilLapse)
					break;
				if (!stepper->isRunning()) {
					stepper->setCurrentPosition(0);
					MoveRelative(1073741823L );
					m_seekMode = CALIBRATION_STEP1;
				}
				break;

			case(CALIBRATION_MOVE_OFF2):
				if(m_MoveOffUntilTimer.elapsed() >= m_nMOVE_OFFUntilLapse) {
					m_seekMode = CALIBRATION_MEASURE;
				}
				break;

			case(CALIBRATION_MEASURE):
				if (!stepper->isRunning()) { // we have to wait for it to have stopped
					m_seekMode = HOMING_FINISH;
					m_bSetToHomeAzimuth = true;
					m_bDoStepsPerRotation = true; // Once stopped, set SPR to stepper position and save to eeprom.
				}
				break;

			default:
				break;
		}
	}
}

int	RotatorClass::GetCalibrationState()
{
	return m_seekMode;
}

//
// Movers
//

void RotatorClass::MoveRelative(const long howFar)
{
	m_nMoveDirection = MOVE_NEGATIVE;
	if (howFar > 0)
		m_nMoveDirection = MOVE_POSITIVE;
	else if(howFar == 0 ) {
		m_nMoveDirection = MOVE_NONE;
		m_seekMode = NOT_MOVING;
		return;
		}
	m_bisAtHome = false;

	motorMoveRelative(howFar);
}


void IRAM_ATTR RotatorClass::ButtonEastCheck()
{
	if (digitalRead(BUTTON_CCW) == LOW)  {
		MoveRelative(-1073741823L);
	}
	else {
		motorStop();
	}
}

void IRAM_ATTR RotatorClass::ButtonWestCheck()
{
	if (digitalRead(BUTTON_CW) == LOW) {
		MoveRelative(1073741823L);
	}
	else {
		motorStop();
	}
}

void RotatorClass::Run()
{
	long stepsFromZero;
	long position;
	float azimuthDelta;

	if (m_seekMode > HOMING_HOME)
		Calibrate();

	if (stepper->isRunning()) {
		m_bWasRunning = true;
		if (m_seekMode == HOMING_HOME && m_HomeFound) { // We're looking for home and found it
			motorStop();
			m_bSetToHomeAzimuth = true; // Need to set home az but not until rotator is stopped;
			m_seekMode = HOMING_FINISH;
			return;
		}
		return;
	}

	if( m_seekMode == HOMING_BACK_HOME) {
		m_bisAtHome = true; // we're back home and done homing.
		m_seekMode = NOT_MOVING;
	}

	if (m_bDoStepsPerRotation) {
		m_bDoStepsPerRotation = false;
		SetStepsPerRotation(m_nHomePosEdgePass2 - m_nHomePosEdgePass1);
		position = stepper->getCurrentPosition();
		azimuthDelta = (float)(position - m_nHomePosEdgePass2) / m_fStepsPerDegree;
		SyncPosition(azimuthDelta + m_Config.homeAzimuth);
		m_nStepsAtHome = 0;
	}

	if (m_bSetToHomeAzimuth) {
		m_bSetToHomeAzimuth = false;
		position = stepper->getCurrentPosition();
		azimuthDelta = (float)(position - m_nStepsAtHome) / m_fStepsPerDegree;
		SyncPosition(azimuthDelta + m_Config.homeAzimuth);
		GoToAzimuth(m_Config.homeAzimuth); // moving to home now that we know where we are
		m_seekMode = HOMING_BACK_HOME;
	}

	if (m_bWasRunning) {
		if(xSemaphoreTake(m_mutex, 0) == pdTRUE) {
			// Always normalize stepper position
			position = stepper->getCurrentPosition();
			while (position >= m_Config.stepsPerRotation)
				position -= m_Config.stepsPerRotation;
			while (position < 0)
				position += m_Config.stepsPerRotation;
			stepper->setCurrentPosition(position);

			if(m_seekMode == NOT_MOVING) {
				m_nMoveDirection = MOVE_NONE;
				m_bWasRunning = false;
				if(digitalRead(HOME_PIN) == LOW)
					m_bisAtHome = true;
			}

			if(m_seekMode == MOVING_GOTO) {
				m_nMoveDirection = MOVE_NONE;
				m_seekMode = NOT_MOVING;
				m_bWasRunning = false;
			}
			xSemaphoreGive(m_mutex);
		}
	}
	else {
		// update m_seekMode;
		m_seekMode = NOT_MOVING;
	} // end if (m_bWasRunning)
}

void RotatorClass::Stop()
{
#ifdef MOTION_LOG
	logMotion(__func__);
#endif

	stepper->forceStop();
	m_seekMode = NOT_MOVING;
}

void RotatorClass::motorStop()
{
	stepper->stopMove();
}

void RotatorClass::motorMoveRelative(const long howFar)
{
	stepper->move(howFar);
}

bool RotatorClass::checkBoundaries(float dTargetAz, float dDomeAz, float dMargin)
{
	float highMark;
	float lowMark;
	float roundedTargetAz;

	// we need to test "large" depending on the heading error and movement coasting
	highMark = ceil(dDomeAz)+dMargin;
	lowMark = ceil(dDomeAz)-dMargin;
	roundedTargetAz = ceil(dTargetAz);

	if(lowMark < 0.0f && highMark > 0.0f) { // we're close to 0 degre but above 0
		if((roundedTargetAz + 2.0f) >= 360.0f)
			roundedTargetAz = (roundedTargetAz + 2.0f) - 360.0f;
		if ( (roundedTargetAz > lowMark) && (roundedTargetAz <= highMark)) {
			return true;
		}
	}
	if ( lowMark > 0.0f && highMark>360.0f ) { // we're close to 0 but from the other side
		if( (roundedTargetAz + 360.0f) > lowMark && (roundedTargetAz + 360.0f) <= highMark) {
			return true;
		}
	}
	if (roundedTargetAz > lowMark && roundedTargetAz <= highMark) {
		return true;
	}

	return false;
}
