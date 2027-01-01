//
//  RTI-Dome.cpp
//  RTI-Dome X2 plugin
//
//  Created by Rodolphe Pineau on 2020/10/4.


#include "RTI-Dome.h"

CRTIDome::CRTIDome()
{
	// set some sane values
	m_pSerx = NULL;
	m_bIsConnected = false;

	m_nNbStepPerRev = 0;
	m_dShutterBatteryVolts = 0.0;

	m_dHomeAz = 0;
	m_dParkAz = 0;

	m_dCurrentAzPosition = 0.0;
	m_dCurrentElPosition = 0.0;

	m_bCalibrating = false;
	m_bParking = false;
	m_bUnParking = false;

	m_bShutterOpened = false;

	m_bParked = true;

	m_fVersion = 0.0;
	m_fShutterVersion = 0.0;

	m_nHomingTries = 0;
	m_nGotoTries = 0;

	m_nCondition = COND_SAFE;
	m_bSaveConditionStatus = false;
	m_cConditionCheckTimer.Reset();

	m_bHomeOnPark = false;
	m_bHomeOnUnpark = false;

	m_bShutterPresent = false;

	m_nConditionStatus = COND_UNKNOWN;

	m_Port.clear();
	m_bNetworkConnected = false;

	m_IpAddress.clear();
	m_SubnetMask.clear();
	m_GatewayIP.clear();
	m_bUseDHCP = false;

	m_nShutterState = CLOSED;

	m_sFirmwareVersion.clear();
	m_sShutterFirmwareVersion.clear();

#ifdef PLUGIN_DEBUG
#if defined(WIN32)
	m_sLogfilePath = getenv("HOMEDRIVE");
	m_sLogfilePath += getenv("HOMEPATH");
	m_sLogfilePath += "\\RTI-RoR-Log.txt";
#else
	m_sLogfilePath = getenv("HOME");
	m_sLogfilePath += "/RTI-Dome-Log.txt";
#endif
	m_sLogFile.open(m_sLogfilePath, std::ios::out |std::ios::trunc);
#endif

#if defined(WIN32)
	m_sConditionStatusfilePath = getenv("HOMEDRIVE");
	m_sConditionStatusfilePath += getenv("HOMEPATH");
	m_sConditionStatusfilePath += "\\RTI_Cond.txt";
#else
	m_sConditionStatusfilePath = getenv("HOME");
	m_sConditionStatusfilePath += "/RTI_Cond.txt";
#endif

#if defined PLUGIN_DEBUG
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Version " << std::fixed << std::setprecision(2) << PLUGIN_VERSION << " build " << __DATE__ << " " << __TIME__ << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Constructor Called." << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Conditions status file : " << m_sConditionStatusfilePath<<std::endl;
	m_sLogFile.flush();
#endif

}

CRTIDome::~CRTIDome()
{
#ifdef	PLUGIN_DEBUG
	// Close LogFile
	if(m_sLogFile.is_open())
		m_sLogFile.close();
#endif
}

int CRTIDome::Connect(const std::string sPortName)
{
	int nErr = PLUGIN_OK;
	bool bDummy = false;
	int nConnectionTimeout = 0;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Called." << std::endl;
	m_sLogFile.flush();
#endif

	// 115200 8N1 DTR
	// nErr = m_pSerx->open(sPortName.c_str(), 115200, SerXInterface::B_NOPARITY, "-DTR_CONTROL 1");
	nErr = m_pSerx->open(sPortName.c_str(), 115200, SerXInterface::B_NOPARITY);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Connection failed, nErr = " << nErr <<  std::endl;
		m_sLogFile.flush();
#endif
		m_bIsConnected = false;
		return nErr;
	}


	m_Port.assign(sPortName);

	m_bIsConnected = true;
	m_bCalibrating = false;
	m_bUnParking = false;

	if(m_Port.size()>=3 && m_Port.find("TCP") != std::string::npos)  {
		m_bNetworkConnected = true;
	}
	else {
		m_bNetworkConnected = false;
		std::this_thread::sleep_for(std::chrono::milliseconds(2500));
		// clear out potential boot messages
		m_pSerx->purgeTxRx();
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] connected to " << sPortName << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] connected via network : " << (m_bNetworkConnected?"Yes":"No") << std::endl;
	m_sLogFile.flush();
#endif

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Getting Firmware." << std::endl;
	m_sLogFile.flush();
#endif

	// if this fails the controller is non responsive
	do {
		nErr = getFirmwareVersion(m_sFirmwareVersion, m_fVersion);
		nConnectionTimeout++;
		if(nConnectionTimeout == 8) {
			if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
				m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Error Getting Firmware : " << nErr << std::endl;
				m_sLogFile.flush();
#endif
				m_bIsConnected = false;
				m_pSerx->close();
				return FIRMWARE_NOT_SUPPORTED;
			}
			else
				break;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
	} while (nErr);

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Got Firmware "<<  m_sFirmwareVersion << "( " << std::fixed << std::setprecision(2) << m_fVersion << ")."<< nErr << std::endl;
	m_sLogFile.flush();
#endif
	if(m_fVersion < 3.0f)  {
		return FIRMWARE_NOT_SUPPORTED;
	}

	nErr = getIpAddress(m_IpAddress);
	if(nErr)
		m_IpAddress = "";
	nErr |= getSubnetMask(m_SubnetMask);
	if(nErr)
		m_SubnetMask = "";
	nErr |= getIPGateway(m_GatewayIP);
	if(nErr)
		m_GatewayIP = "";
	nErr |= getUseDHCP(m_bUseDHCP);
	if(nErr)
		m_bUseDHCP = false;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	if(nErr) {
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Board without network feature." << std::endl;
		m_sLogFile.flush();
	}
#endif


	nErr = getDomeParkAz(m_dCurrentAzPosition);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] getDomeParkAz nErr : " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	nErr = getDomeHomeAz(m_dHomeAz);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] getDomeHomeAz nErr : " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	sendShutterHello();
	std::this_thread::sleep_for(std::chrono::milliseconds(250));
	getShutterPresent(bDummy);
	// we need to get the initial state
	getShutterState(m_nShutterState);

	return PLUGIN_OK;
}

void CRTIDome::Disconnect()
{
	if(m_bIsConnected) {
		abortCurrentCommand();
		m_pSerx->purgeTxRx();
		m_pSerx->close();
	}
	m_bIsConnected = false;
	m_bCalibrating = false;
	m_bUnParking = false;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bIsConnected : " << (m_bIsConnected?"true":"false") << std::endl;
	m_sLogFile.flush();
#endif
}

int CRTIDome::deviceCommand(const std::string sCmd, std::string &sResp, char respCmdCode, int nTimeout, char cEndOfResponse)
{
	int nErr = PLUGIN_OK;
	unsigned long  ulBytesWrite;
	std::string localResp;
	int nBytesWaiting;

	if(!m_bIsConnected)
		return ERR_COMMNOLINK;

	nErr = m_pSerx->bytesWaitingRx(nBytesWaiting);
	if(nBytesWaiting) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [nBytesWaiting] calling purgeTxR"<< std::endl;
		m_sLogFile.flush();
#endif
		m_pSerx->purgeTxRx();
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Sending : '" << sCmd <<  "'" << std::endl;
	m_sLogFile.flush();
#endif
	nErr = m_pSerx->writeFile((void *)(sCmd.c_str()), sCmd.size(), ulBytesWrite);
	m_pSerx->flushTx();

	if(nErr){
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] writeFile error : " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	if (respCmdCode == 0x00)
		return nErr;

	// read response
	nErr = readResponse(localResp, nTimeout, cEndOfResponse);
	if(nErr)
		return nErr;

	if(!localResp.size())
		return BAD_CMD_RESPONSE;

	if(localResp.at(0) != respCmdCode)
		nErr = BAD_CMD_RESPONSE;

	sResp = localResp.substr(1, localResp.size());

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response : " << sResp << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::readResponse(std::string &sResp, int nTimeout, char cEndOfResponse)
{
	int nErr = PLUGIN_OK;
	char pszBuf[SERIAL_BUFFER_SIZE];
	unsigned long ulBytesRead = 0;
	unsigned long ulTotalBytesRead = 0;
	char *pszBufPtr;
	int nBytesWaiting = 0 ;
	int nbTimeouts = 0;

	sResp.clear();
	std::memset(pszBuf, 0, SERIAL_BUFFER_SIZE);
	pszBufPtr = pszBuf;

	do {
		nErr = m_pSerx->bytesWaitingRx(nBytesWaiting);
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 3
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nBytesWaiting = " << nBytesWaiting << std::endl;
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nBytesWaiting nErr = " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		if(!nBytesWaiting) {
			nbTimeouts += MAX_READ_WAIT_TIMEOUT;
			if(nbTimeouts >= nTimeout) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 3
				m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bytesWaitingRx timeout, no data for" << nbTimeouts <<" ms" << std::endl;
				m_sLogFile.flush();
#endif
				nErr = COMMAND_TIMEOUT;
				break;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(MAX_READ_WAIT_TIMEOUT));
			continue;
		}
		nbTimeouts = 0;
		if(ulTotalBytesRead + nBytesWaiting <= SERIAL_BUFFER_SIZE)
			nErr = m_pSerx->readFile(pszBufPtr, nBytesWaiting, ulBytesRead, nTimeout);
		else {
			nErr = ERR_RXTIMEOUT;
			break; // buffer is full.. there is a problem !!
		}
		if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] readFile error." << std::endl;
			m_sLogFile.flush();
#endif
			return nErr;
		}

		if (ulBytesRead != nBytesWaiting) { // timeout
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] readFile Timeout Error." << std::endl;
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] readFile nBytesWaiting = " << nBytesWaiting << std::endl;
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] readFile ulBytesRead =" << ulBytesRead << std::endl;
			m_sLogFile.flush();
#endif
		}

		ulTotalBytesRead += ulBytesRead;
		pszBufPtr+=ulBytesRead;
	} while (ulTotalBytesRead < SERIAL_BUFFER_SIZE  && *(pszBufPtr-1) != cEndOfResponse);


#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] pszBuf = '" << pszBuf << "'" << std::endl;
	m_sLogFile.flush();
#endif


	if(!ulTotalBytesRead)
		nErr = COMMAND_TIMEOUT; // we didn't get an answer.. so timeout
	else
		*(pszBufPtr-1) = 0; //remove the cEndOfResponse

	sResp.assign(pszBuf);
	return nErr;
}


int CRTIDome::getDomeAz(double &dDomeAz)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;

	ssCmd << GOTO_ROTATOR << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, GOTO_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	// convert Az string to double
	try {
		dDomeAz = std::stof(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		dDomeAz = 0;
	}

	m_dCurrentAzPosition = dDomeAz;

	if(m_cConditionCheckTimer.GetElapsedSeconds() > SAFE_CHECK_INTERVAL) {
		writeConditionStatus();
		m_cConditionCheckTimer.Reset();
	}
	return nErr;
}

int CRTIDome::getDomeEl(double &dDomeEl)
{
	int nErr = PLUGIN_OK;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;

	if(!m_bShutterOpened)
	{
		dDomeEl = 0.0;
		return nErr;
	}
	else {
		dDomeEl = 90.0;
		return nErr;
	}

}


int CRTIDome::getDomeHomeAz(double &dAz)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;

	ssCmd << HOMEAZ_ROTATOR << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, HOMEAZ_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	// convert Az string to double
	try {
		dAz = std::stof(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		dAz = 0;
	}

	m_dHomeAz = dAz;
	return nErr;
}

int CRTIDome::getDomeParkAz(double &dAz)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;

	ssCmd << PARKAZ_ROTATOR << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, PARKAZ_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	// convert Az string to double
	try {
		dAz = std::stof(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		dAz = 0;
	}

	m_dParkAz = dAz;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_dParkAz = " << std::fixed << std::setprecision(2) << m_dParkAz << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}


int CRTIDome::getShutterState(int &nState)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	std::vector<std::string> shutterStateFileds;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		nState = SHUTTER_ERROR;
		return nErr;
	}

	if(m_bCalibrating)
		return nErr;

	ssCmd << STATE_SHUTTER << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, STATE_SHUTTER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		nState = SHUTTER_ERROR;
		return nErr;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response =  " << sResp << std::endl;
	m_sLogFile.flush();
#endif

	try {
		nState = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nState = 0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nState =  " << nState << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}


int CRTIDome::getDomeStepPerRev(int &nStepPerRev)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << STEPSPER_ROTATOR << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, STEPSPER_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	try {
		nStepPerRev = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nStepPerRev = 0;
	}
	m_nNbStepPerRev = nStepPerRev;
	return nErr;
}

int CRTIDome::setDomeStepPerRev(int nStepPerRev)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	m_nNbStepPerRev = nStepPerRev;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << STEPSPER_ROTATOR << nStepPerRev  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, STEPSPER_ROTATOR);
	return nErr;
}

int CRTIDome::getBatteryLevels(double &domeVolts, double &dDomeCutOff, double &dShutterVolts, double &dShutterCutOff)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	std::vector<std::string> voltsFields;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;
	// Dome
	ssCmd << VOLTS_ROTATOR << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, VOLTS_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	nErr = parseFields(sResp, voltsFields, ',');
	if(nErr) {
		return PLUGIN_OK;
	}
	if(!voltsFields.size()) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] voltsFields is empty" << std::endl;
		m_sLogFile.flush();
#endif
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

	if(voltsFields.size()>1) {
		try {
			domeVolts = std::stof(voltsFields[0]);
			dDomeCutOff = std::stof(voltsFields[1]);
		}
		catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
			m_sLogFile.flush();
#endif
			domeVolts = 0;
			dDomeCutOff = 0;
		}
	}
	else {
		domeVolts = 0;
		dDomeCutOff = 0;
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

	domeVolts = domeVolts / 100.0;
	dDomeCutOff = dDomeCutOff / 100.0;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] domeVolts = " << std::fixed << std::setprecision(2) << domeVolts << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] dDomeCutOff = " << std::fixed << std::setprecision(2) << dDomeCutOff << std::endl;
	m_sLogFile.flush();
#endif

	dShutterVolts  = 0;
	dShutterCutOff = 0;
	if(m_bShutterPresent) {
		std::stringstream().swap(ssCmd);
		ssCmd << VOLTS_SHUTTER << "#";
		nErr = deviceCommand(ssCmd.str(), sResp, VOLTS_SHUTTER);
		if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
			m_sLogFile.flush();
#endif
			dShutterVolts = -1;
			dShutterCutOff = -1;
			return nErr;
		}
		nErr = parseFields(sResp, voltsFields, ',');

		if(!voltsFields.size()) { // no shutter value
			dShutterVolts = -1;
			dShutterCutOff = -1;
			return nErr;
		}

		try {
			dShutterVolts = std::stof(voltsFields[0]);
			dShutterCutOff = std::stof(voltsFields[1]);
		}
		catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
			m_sLogFile.flush();
#endif
			dShutterVolts = 0;
			dShutterCutOff = 0;
		}

		dShutterVolts = dShutterVolts / 100.0;
		dShutterCutOff = dShutterCutOff / 100.0;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] shutterVolts = " << std::fixed << std::setprecision(2) << dShutterVolts << std::endl;
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] dShutterCutOff = " << std::fixed << std::setprecision(2) << dShutterCutOff << std::endl;
		m_sLogFile.flush();
#endif
	}

	return nErr;
}

int CRTIDome::setBatteryCutOff(double dDomeCutOff, double dShutterCutOff)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	int nRotCutOff, nShutCutOff;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return nErr;

	nRotCutOff = int(dDomeCutOff * 100.0);
	nShutCutOff = int(dShutterCutOff * 100.0);

	// Dome
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nRotCutOff = " << std::dec << nRotCutOff << std::endl;
	m_sLogFile.flush();
#endif
	ssCmd << VOLTS_ROTATOR << nRotCutOff  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, VOLTS_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] dDomeCutOff ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	if(m_bShutterPresent) {
		// Shutter
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nShutCutOff = " << std::dec << nShutCutOff << std::endl;
		m_sLogFile.flush();
#endif
		std::stringstream().swap(ssCmd);
		ssCmd << VOLTS_SHUTTER << nShutCutOff  << "#";
		nErr = deviceCommand(ssCmd.str(), sResp, VOLTS_SHUTTER);
		if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] dShutterCutOff ERROR = " << sResp << std::endl;
			m_sLogFile.flush();
#endif
			return nErr;
		}
	}
	return nErr;
}

bool CRTIDome::isDomeMoving()
{
	bool bIsMoving;
	int nTmp;
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SLEW_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SLEW_ROTATOR);
	if(nErr & !m_bCalibrating) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return false;
	}
	else if (nErr & m_bCalibrating) {
		return true;
	}

	bIsMoving = false;
	try {
		nTmp = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nTmp = MOVE_NONE;
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nTmp : " << nTmp << std::endl;
	m_sLogFile.flush();
#endif
	if(nTmp != MOVE_NONE)
		bIsMoving = true;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bIsMoving : " << (bIsMoving?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return bIsMoving;
}

bool CRTIDome::isDomeAtHome()
{
	bool bAthome;
	int nTmp;
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << HOMESTATUS_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, HOMESTATUS_ROTATOR);
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response = " << sResp << std::endl;
	m_sLogFile.flush();
#endif
	if(nErr) {
		return false;
	}

	bAthome = false;
	try {
		nTmp = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nTmp = ATHOME;
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nTmp : " << nTmp << std::endl;
	m_sLogFile.flush();
#endif
	if(nTmp == ATHOME)
		bAthome = true;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bAthome : " << (bAthome?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return bAthome;
}

int CRTIDome::syncDome(double dAz, double dEl)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	m_dCurrentAzPosition = dAz;

	ssCmd << SYNC_ROTATOR << std::fixed << std::setprecision(2) << dAz << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SYNC_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	// TODO : Also set Elevation when supported by the firmware.
	// m_dCurrentElPosition = dEl;
	return nErr;
}

int CRTIDome::parkDome()
{
	int nErr = PLUGIN_OK;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

#ifdef PLUGIN_DEBUG
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Parking Dome" << std::endl;
	m_sLogFile.flush();
#endif

	if(m_bHomeOnPark) {
		m_bParking = true;
		nErr = goHome();
	} else
		nErr = gotoAzimuth(m_dParkAz);

	return nErr;

}

int CRTIDome::unparkDome()
{
	if(m_bHomeOnUnpark) {
		m_bUnParking = true;
		goHome();
	}
	else {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_dParkAz = " << std::fixed << std::setprecision(2) << m_dParkAz << std::endl;
		m_sLogFile.flush();
#endif
		syncDome(m_dParkAz, m_dCurrentElPosition);
		m_bParked = false;
		m_bUnParking = false;
	}

	return 0;
}

int CRTIDome::gotoAzimuth(double dNewAz)
{
	int nErr = PLUGIN_OK;
	double domeVolts;
	double dDomeCutOff;
	double dShutterVolts;
	double dShutterCutOff;
	bool bDummy;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	getShutterPresent(bDummy);
	if(m_bShutterPresent) {
		getBatteryLevels(domeVolts, dDomeCutOff, dShutterVolts, dShutterCutOff);
		if(dShutterVolts < dShutterCutOff)
			return ERR_DEVICEPARKED; // dome has parked to charge the shutter battery, don't move !
	}
	while(dNewAz >= 360)
		dNewAz = dNewAz - 360;

	ssCmd << GOTO_ROTATOR << std::fixed << std::setprecision(2) << dNewAz << "#";
#ifdef PLUGIN_DEBUG
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Goto " << dNewAz <<" command '" << ssCmd.str() << "'" << std::endl;
	m_sLogFile.flush();

#endif
	nErr = deviceCommand(ssCmd.str(), sResp, GOTO_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	m_dGotoAz = dNewAz;
	return nErr;
}

int CRTIDome::openShutter()
{
	int nErr = PLUGIN_OK;
	bool bDummy;
	std::stringstream ssCmd;
	std::string sResp;
	double domeVolts;
	double dDomeCutOff;
	double dShutterVolts;
	double dShutterCutOff;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return PLUGIN_OK;

	getShutterPresent(bDummy);
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bShutterPresent : " << (m_bShutterPresent?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif
	if(!m_bShutterPresent) {
		return PLUGIN_OK;
	}

	getBatteryLevels(domeVolts, dDomeCutOff, dShutterVolts, dShutterCutOff);
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Opening shutter" << std::endl;
	m_sLogFile.flush();
#endif

	ssCmd << OPEN_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, OPEN_SHUTTER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << nErr << std::endl;
		m_sLogFile.flush();
#endif
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response = " << sResp << std::endl;
	m_sLogFile.flush();
#endif

	if(sResp.size() && sResp.at(0) == 'L') { // battery LOW.. can't open
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Voltage too low to open" << std::endl;
		m_sLogFile.flush();
#endif
		nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_BATTERY_LOW);
	}
	if(sResp.size() && sResp.at(0) == 'R') { // Condition unsafe. can't open
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Unsafe to open" << std::endl;
		m_sLogFile.flush();
#endif
		nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_UNSAFE);
	}

	return nErr;
}

int CRTIDome::closeShutter()
{
	int nErr = PLUGIN_OK;
	bool bDummy;
	std::stringstream ssCmd;
	std::string sResp;
	double domeVolts;
	double dDomeCutOff;
	double dShutterVolts;
	double dShutterCutOff;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return PLUGIN_OK;

	getShutterPresent(bDummy);
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bShutterPresent = " << (m_bShutterPresent?"Yes":"No") << std::endl;
	m_sLogFile.flush();
#endif

	if(!m_bShutterPresent) {
		return PLUGIN_OK;
	}

	getBatteryLevels(domeVolts, dDomeCutOff, dShutterVolts, dShutterCutOff);

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Closing shutter" << std::endl;
	m_sLogFile.flush();
#endif

	ssCmd << CLOSE_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, CLOSE_SHUTTER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR Closing shutter : " << nErr << std::endl;
		m_sLogFile.flush();
#endif
	}

	if(sResp.size() && sResp.at(0) == 'L') { // batteryb LOW.. can't close :(
		nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_BATTERY_LOW);
	}

	return nErr;
}

int CRTIDome::getFirmwareVersion(std::string &sVersion, float &fVersion)
{
	int nErr = PLUGIN_OK;
	int i;
	std::stringstream ssCmd;
	std::string sResp;
	std::vector<std::string> firmwareFields;
	std::vector<std::string> versionFields;
	std::string strVersion;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return PLUGIN_OK;

	ssCmd << VERSION_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, VERSION_ROTATOR, 10000);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response = " << sResp << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response len = " << sResp.size() << std::endl;
	m_sLogFile.flush();
#endif

	nErr = parseFields(sResp,firmwareFields, 'v');
	if(nErr) {
		sVersion = "N/A";
		fVersion = 0.0;
		return PLUGIN_OK;
	}
	if(!firmwareFields.size()) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] firmwareFields is empty" << std::endl;
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] response len = " << sResp.size() << std::endl;
		m_sLogFile.flush();
#endif
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

	if(firmwareFields.size()>0) {
		nErr = parseFields(firmwareFields[0],versionFields, '.');
		if(versionFields.size()>1) {
			strVersion=versionFields[0]+".";
			for(i=1; i<versionFields.size(); i++) {
				strVersion+=versionFields[i];
			}
			sVersion.assign(sResp);
			try {
				fVersion = std::stof(strVersion);
			}
			catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
				m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
				m_sLogFile.flush();
#endif
				fVersion = 0;
			}
		}
		else {
			sVersion.assign(sResp);
			fVersion = 0.0;
		}
	}
	return nErr;
}

int CRTIDome::getFirmwareVersion(float &fVersion)
{
	int nErr = PLUGIN_OK;

	if(m_fVersion == 0.0f) {
		nErr = getFirmwareVersion(m_sFirmwareVersion, m_fVersion);
		if(nErr)
			return nErr;
	}

	fVersion = m_fVersion;

	return nErr;
}

int CRTIDome::getShutterFirmwareVersion(std::string &sVersion, float &fVersion)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	std::vector<std::string> firmwareFields;
	std::vector<std::string> versionFields;
	std::string strVersion;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating)
		return PLUGIN_OK;

	ssCmd << VERSION_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, VERSION_SHUTTER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	nErr = parseFields(sResp,firmwareFields, 'V');
	if(nErr) {
		sVersion = "N/A";
		fVersion = 0.0;
		return PLUGIN_OK;
	}

	if(firmwareFields.size()>0) {
		try {
			sVersion.assign(firmwareFields[0]);
			fVersion = std::stof(firmwareFields[0]);
		}
		catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
			m_sLogFile.flush();
#endif
			fVersion = 0;
		}
	}
	else {
		sVersion = "N/A";
		fVersion = 0.0;
	}
	return nErr;
}

int CRTIDome::goHome()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(m_bCalibrating) {
		return PLUGIN_OK;
	}
	else if(isDomeAtHome()){
		return PLUGIN_OK;
	}
#ifdef PLUGIN_DEBUG
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "]" << std::endl;
	m_sLogFile.flush();
#endif

	m_nHomingTries = 0;
	ssCmd << HOME_ROTATOR  << "#";

#ifdef PLUGIN_DEBUG
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Homing command '" << ssCmd.str() << "'" << std::endl;
	m_sLogFile.flush();

#endif

	nErr = deviceCommand(ssCmd.str(), sResp, HOME_ROTATOR);
	if(nErr) {
#ifdef PLUGIN_DEBUG
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	return nErr;
}

int CRTIDome::calibrate()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << CALIBRATE_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, CALIBRATE_ROTATOR);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	m_bCalibrating = true;

	return nErr;
}

int CRTIDome::isGoToComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;
	double dDomeAz = 0;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	bComplete = false;
	if(isDomeMoving()) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Dome is still moving" << std::endl;
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	getDomeAz(dDomeAz);

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] DomeAz = " << std::fixed << std::setprecision(2) << dDomeAz << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_dGotoAz = " << std::fixed << std::setprecision(2) << m_dGotoAz << std::endl;
	m_sLogFile.flush();
#endif

	if(checkBoundaries(m_dGotoAz, dDomeAz)) {
		bComplete = true;
		m_nGotoTries = 0;
	}
	else {
		// we're not moving and we're not at the final destination !!!
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ***** ERROR **** domeAz = " << std::fixed << std::setprecision(2) << dDomeAz << ", m_dGotoAz =" << std::fixed << std::setprecision(2) << m_dGotoAz << std::endl;
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_dGotoAz = " << std::fixed << std::setprecision(2) << m_dGotoAz << std::endl;
		m_sLogFile.flush();
#endif
		if(m_nGotoTries == 0) {
			bComplete = false;
			m_nGotoTries = 1;
			gotoAzimuth(m_dGotoAz);
		}
		else {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] After retry ***** ERROR **** domeAz = " << std::fixed << std::setprecision(2) << dDomeAz << ", m_dGotoAz =" << std::fixed << std::setprecision(2) << m_dGotoAz << std::endl;
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] After retry m_dGotoAz = " << std::fixed << std::setprecision(2) << m_dGotoAz << std::endl;
			m_sLogFile.flush();
#endif
			m_nGotoTries = 0;
			nErr = ERR_CMDFAILED;
		}
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}


bool CRTIDome::checkBoundaries(double dTargetAz, double dDomeAz, double dMargin)
{
	double highMark;
	double lowMark;
	double roundedGotoAz;

	// we need to test "large" depending on the heading error and movement coasting
	highMark = std::ceil(dDomeAz)+dMargin;
	lowMark = std::ceil(dDomeAz)-dMargin;
	roundedGotoAz = std::ceil(dTargetAz);

	if(lowMark < 0 && highMark > 0) { // we're close to 0 degre but above 0
		if((roundedGotoAz+2) >= 360)
			roundedGotoAz = (roundedGotoAz+2)-360;
		if ( (roundedGotoAz > lowMark) && (roundedGotoAz <= highMark)) {
			return true;
		}
	}
	if ( lowMark > 0 && highMark>360 ) { // we're close to 0 but from the other side
		if( (roundedGotoAz+360) > lowMark && (roundedGotoAz+360) <= highMark) {
			return true;
		}
	}
	if (roundedGotoAz > lowMark && roundedGotoAz <= highMark) {
		return true;
	}

	return false;
}


int CRTIDome::isOpenComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;
	bool bDummy;
	if(!m_bIsConnected)
		return NOT_CONNECTED;

	getShutterPresent(bDummy);
	if(!m_bShutterPresent) {
		bComplete = true; // no shuter, report open by default
		return PLUGIN_OK;
	}

	nErr = getShutterState(m_nShutterState);
	if(nErr)
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	if(m_nShutterState == OPEN){
		m_bShutterOpened = true;
		bComplete = true;
		m_dCurrentElPosition = 90.0;
	}
	else {
		m_bShutterOpened = false;
		bComplete = false;
		m_dCurrentElPosition = 0.0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::isCloseComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;
	bool bDummy;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	getShutterPresent(bDummy);
	if(!m_bShutterPresent) {
		bComplete = false; // no shuter, report open by default
		return PLUGIN_OK;
	}

	nErr = getShutterState(m_nShutterState);
	if(nErr)
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	if(m_nShutterState == CLOSED){
		m_bShutterOpened = false;
		bComplete = true;
		m_dCurrentElPosition = 0.0;
	}
	else {
		m_bShutterOpened = true;
		bComplete = false;
		m_dCurrentElPosition = 90.0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}


int CRTIDome::isParkComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;
	double dDomeAz=0;
	bool bFoundHome;

	if(!m_bIsConnected)
		return NOT_CONNECTED;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bParking = " << (m_bParking?"True":"False") << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	if(isDomeMoving()) {
		getDomeAz(dDomeAz);
		bComplete = false;
		return nErr;
	}

	if(m_bParking) {
		bComplete = false;
		nErr = isFindHomeComplete(bFoundHome);
		if(bFoundHome) { // we're home, now park
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
			m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] found home, now parking" << std::endl;
			m_sLogFile.flush();
#endif
			m_bParking = false;
			nErr = gotoAzimuth(m_dParkAz);
		}
		return nErr;
	}

	getDomeAz(dDomeAz);

	if(checkBoundaries(m_dParkAz, dDomeAz)) {
		m_bParked = true;
		bComplete = true;
	}
	else {
		// we're not moving and we're not at the final destination !!!
		bComplete = false;
		m_bParked = false;
		nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::isUnparkComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;

	bComplete = false;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bParked) {
		bComplete = true;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] UNPARKED" << std::endl;
		m_sLogFile.flush();
#endif
	}
	else if (m_bUnParking) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] unparking.. checking if we're home" << std::endl;
		m_sLogFile.flush();
#endif
		nErr = isFindHomeComplete(bComplete);
		if(nErr)
			return nErr;
		if(bComplete) {
			m_bParked = false;
		}
		else {
			m_bParked = true;
		}
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bParked = " << (m_bParked?"True":"False") << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::isFindHomeComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "]" << std::endl;
	m_sLogFile.flush();
#endif

	if(isDomeMoving()) {
		bComplete = false;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] still moving" << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	if(isDomeAtHome()){
		bComplete = true;
		if(m_bUnParking)
			m_bParked = false;
		syncDome(m_dHomeAz, m_dCurrentElPosition);
		m_nHomingTries = 0;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] At Home" << std::endl;
		m_sLogFile.flush();
#endif
	}
	else {
		// we're not moving and we're not at the home position !!!
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Not moving and not at home !!!" << std::endl;
		m_sLogFile.flush();
#endif
		bComplete = false;
		m_bParked = false;
		// sometimes we pass the home sensor and we don't detect it.
		// so give it another try
		if(m_nHomingTries == 0) {
			m_nHomingTries = 1;
			goHome();
		}
		else {
			m_nHomingTries = 0;
			nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
		}
	}

	return nErr;
}


int CRTIDome::isCalibratingComplete(bool &bComplete)
{
	int nErr = PLUGIN_OK;
	double dDomeAz = 0;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(isDomeMoving()) {
		bComplete = false;
		return nErr;
	}


	nErr = getDomeAz(dDomeAz);

	if (std::ceil(m_dHomeAz) != std::ceil(dDomeAz)) {
		// We need to resync the current position to the home position.
		m_dCurrentAzPosition = m_dHomeAz;
		syncDome(m_dCurrentAzPosition,m_dCurrentElPosition);
		bComplete = true;
	}

	nErr = getDomeStepPerRev(m_nNbStepPerRev);
	bComplete = true;
	m_bCalibrating = false;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_nNbStepPerRev = " << m_nNbStepPerRev << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bCalibrating = " << (m_bCalibrating?"True":"False") << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bComplete = " << (bComplete?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif
	return nErr;
}


int CRTIDome::abortCurrentCommand()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	m_bParked = false;
	m_bCalibrating = false;
	m_bParking = false;
	m_bUnParking = false;
	m_nGotoTries = 1;   // prevents the goto retry
	m_nHomingTries = 1; // prevents the find home retry

	ssCmd << ABORT  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ABORT);

	getDomeAz(m_dGotoAz);

	return nErr;
}

int CRTIDome::sendShutterHello()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << HELLO  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, HELLO);
	return nErr;
}

int CRTIDome::getShutterPresent(bool &bShutterPresent)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	ssCmd << IS_SHUTTER_PRESENT  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IS_SHUTTER_PRESENT);
	if(nErr) {
		return nErr;
	}
	m_bShutterPresent = false;
	if(sResp.size())
		m_bShutterPresent = (sResp.at(0)=='1') ? true : false;
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] sResp = " << sResp << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bShutterPresent = " << (m_bShutterPresent?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	bShutterPresent = m_bShutterPresent;
	if(m_bShutterPresent && m_sShutterFirmwareVersion.size() == 0)
		getShutterFirmwareVersion(m_sShutterFirmwareVersion, m_fShutterVersion);

	return nErr;
}

#pragma mark - Getter / Setter

int CRTIDome::getNbTicksPerRev()
{
	if(m_bIsConnected)
		getDomeStepPerRev(m_nNbStepPerRev);

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_nNbStepPerRev = " << m_nNbStepPerRev << std::endl;
	m_sLogFile.flush();
#endif

	return m_nNbStepPerRev;
}

int CRTIDome::setNbTicksPerRev(int nSteps)
{
	int nErr = PLUGIN_OK;

	if(m_bIsConnected)
		nErr = setDomeStepPerRev(nSteps);
	return nErr;
}

double CRTIDome::getHomeAz()
{
	if(m_bIsConnected)
		getDomeHomeAz(m_dHomeAz);
	return m_dHomeAz;
}

int CRTIDome::setHomeAz(double dAz)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	m_dHomeAz = dAz;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << HOMEAZ_ROTATOR << std::fixed << std::setprecision(2) << dAz << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, HOMEAZ_ROTATOR);
	return nErr;
}


double CRTIDome::getParkAz()
{
	if(m_bIsConnected)
		getDomeParkAz(m_dParkAz);

	return m_dParkAz;

}

int CRTIDome::setParkAz(double dAz)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	m_dParkAz = dAz;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << PARKAZ_ROTATOR << std::fixed << std::setprecision(2) << dAz << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, PARKAZ_ROTATOR);
	return nErr;
}


double CRTIDome::getCurrentAz()
{

	if(m_bIsConnected) {
		getDomeAz(m_dCurrentAzPosition);
	}
	return m_dCurrentAzPosition;
}

double CRTIDome::getCurrentEl()
{
	if(m_bIsConnected)
		getDomeEl(m_dCurrentElPosition);

	return m_dCurrentElPosition;
}

int CRTIDome::getDoubleShutterEnabled(bool &bEnable)
{

	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	bEnable = false;

	if(!m_bIsConnected)
		return NOT_CONNECTED;
	ssCmd << DOUBLE_SHUTTER << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, DOUBLE_SHUTTER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	bEnable = (std::stoi(sResp) == 1);
	return nErr;
}

int CRTIDome::setDoubleShutterEnabled(bool bEnable)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << DOUBLE_SHUTTER << (bEnable?1:0) << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, DOUBLE_SHUTTER);
	return nErr;
}

int CRTIDome::getDoubleShutterOrder(bool &bBottomFirst)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	bBottomFirst = false;

	if(!m_bIsConnected)
		return NOT_CONNECTED;
	ssCmd << SHUTTER_ORDER << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SHUTTER_ORDER);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}
	bBottomFirst = (std::stoi(sResp) == BOTTOM_FIRST);
	return nErr;

}

int CRTIDome::setDoubleShutterOrder(bool bBottomFirst)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SHUTTER_ORDER << (bBottomFirst?BOTTOM_FIRST:TOP_FIRST) << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SHUTTER_ORDER);
	return nErr;
}

int CRTIDome::getDefaultDir(bool &bNormal)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	bNormal = true;

	ssCmd << REVERSED_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, REVERSED_ROTATOR);
	if(nErr) {
		return nErr;
	}
	try {
		bNormal = std::stoi(sResp) ? false:true;
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		bNormal = true;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bNormal = " << (bNormal?"True":"False") << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::setDefaultDir(bool bNormal)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	std::stringstream ssTmp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << REVERSED_ROTATOR << (bNormal?"0":"1") << "#";

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] bNormal = " << (bNormal?"True":"False") << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ssTmp = " << ssCmd.str() << std::endl;
	m_sLogFile.flush();
#endif

	nErr = deviceCommand(ssCmd.str(), sResp, REVERSED_ROTATOR);
	return nErr;

}

int CRTIDome::getConditionSensorStatus(int &nStatus)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	nStatus = COND_SAFE;

	ssCmd << CONDITION_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, CONDITION_SHUTTER);
	if(nErr) {
		return nErr;
	}

	try {
		nStatus = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nStatus = COND_UNKNOWN;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nStatus = " << (nStatus?"Safe":"Unsafe") << std::endl;
	m_sLogFile.flush();
#endif

	m_nCondition = nStatus;
	return nErr;
}

int CRTIDome::getRotationSpeed(int &nSpeed)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SPEED_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SPEED_ROTATOR);
	if(nErr) {
		return nErr;
	}

	try{
		nSpeed = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nSpeed = 0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nSpeed = " << nSpeed << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::setRotationSpeed(int nSpeed)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SPEED_ROTATOR << nSpeed << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SPEED_ROTATOR);
	return nErr;
}


int CRTIDome::getRotationAcceleration(int &nAcceleration)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ACCELERATION_ROTATOR  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACCELERATION_ROTATOR);
	if(nErr) {
		return nErr;
	}

	try {
		nAcceleration = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nAcceleration = 0;
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nAcceleration = " << nAcceleration << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::setRotationAcceleration(int nAcceleration)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ACCELERATION_ROTATOR << nAcceleration << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACCELERATION_ROTATOR);

	return nErr;
}

int CRTIDome::getShutterSpeed(int &nSpeed)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		nSpeed = 0;
		return PLUGIN_OK;
	}

	ssCmd << SPEED_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SPEED_SHUTTER);
	if(nErr) {
		return nErr;
	}

	try {
		nSpeed = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nSpeed = 0;
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nSpeed = " << nSpeed << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

int CRTIDome::setShutterSpeed(int nSpeed)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		return PLUGIN_OK;
	}

	ssCmd << SPEED_SHUTTER << nSpeed << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SPEED_SHUTTER);

	return nErr;
}

int CRTIDome::getShutterAcceleration(int &nAcceleration)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		nAcceleration = 0;
		return PLUGIN_OK;
	}

	ssCmd << ACCELERATION_SHUTTER  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACCELERATION_SHUTTER);
	if(nErr) {
		return nErr;
	}

	try {
		nAcceleration = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nAcceleration = 0;
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nAcceleration = " << nAcceleration << std::endl;
	m_sLogFile.flush();
#endif
	return nErr;
}

int CRTIDome::setShutterAcceleration(int nAcceleration)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		return PLUGIN_OK;
	}

	ssCmd << ACCELERATION_SHUTTER << nAcceleration << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACCELERATION_SHUTTER);
	return nErr;
}

void CRTIDome::setHomeOnPark(const bool bEnabled)
{
	m_bHomeOnPark = bEnabled;
}

void CRTIDome::setHomeOnUnpark(const bool bEnabled)
{
	m_bHomeOnUnpark = bEnabled;
}

int	CRTIDome::getSutterWatchdogTimerValue(int &nValue)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		nValue = 0;
		return PLUGIN_OK;
	}

	ssCmd << WATCHDOG_INTERVAL  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, WATCHDOG_INTERVAL);
	if(nErr) {
		return nErr;
	}

	try {
		nValue = std::stoi(sResp)/1000; // value is in ms
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nValue = 0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nValue = " << nValue << std::endl;
	m_sLogFile.flush();
#endif
	return nErr;
}

int	CRTIDome::setSutterWatchdogTimerValue(const int &nValue)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	if(!m_bShutterPresent) {
		return PLUGIN_OK;
	}

	ssCmd << WATCHDOG_INTERVAL << (nValue * 1000) << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, WATCHDOG_INTERVAL);
	return nErr;
}

int CRTIDome::getConditionAction(int &nAction)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << CONDITION_ROTATOR_ACTION  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, CONDITION_ROTATOR_ACTION);
	if(nErr) {
		return nErr;
	}

	try {
		nAction = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nAction = 0;
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] nAction = " << nAction << std::endl;
	m_sLogFile.flush();
#endif
	return nErr;

}

int CRTIDome::setConditionAction(const int &nAction)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << CONDITION_ROTATOR_ACTION << nAction << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, CONDITION_ROTATOR_ACTION);
	return nErr;

}

int CRTIDome::getSSID(std::string &sSSID)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SSID << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SSID);
	if(nErr) {
		return nErr;
	}

	try {
		sSSID.assign(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		sSSID.clear();
	}

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] sSSID = " << std::uppercase << std::setfill('0') << std::setw(4) << std::hex << sSSID << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;

}

int CRTIDome::setSSID(const std::string sSSID)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SSID << sSSID << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SSID);
	return nErr;

}

int CRTIDome::getShutterSSID(std::string &sSSID)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SHUTTER_SSID << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SHUTTER_SSID);
	if(nErr) {
		return nErr;
	}

	try {
		sSSID.assign(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		sSSID.clear();
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] sSSID = " << std::uppercase << std::setfill('0') << std::setw(4) << std::hex << sSSID << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;

}
int CRTIDome::isSSIDSet(const std::string sSSID, bool &bSet)
{
	int nErr = PLUGIN_OK;
	std::string ctrlSSID;

	bSet = false;
	nErr = getShutterSSID(ctrlSSID);
	if(nErr)
		return nErr;
	if(ctrlSSID == sSSID)
		bSet = true;

	return nErr;
}


int CRTIDome::restoreDomeMotorSettings()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << RESTORE_MOTOR_DEFAULT << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, RESTORE_MOTOR_DEFAULT);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}

	return nErr;
}

int CRTIDome::restoreShutterMotorSettings()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;
	int nDummy;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << SHUTTER_RESTORE_MOTOR_DEFAULT << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, SHUTTER_RESTORE_MOTOR_DEFAULT);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	nErr = getShutterAcceleration(nDummy);
	nErr |= getShutterSpeed(nDummy);
	return nErr;
}

void CRTIDome::enableConditionStatusFile(bool bEnable)
{
	m_bSaveConditionStatus = bEnable;
}

void CRTIDome::getConditionStatusFileName(std::string &fName)
{
	fName.assign(m_sConditionStatusfilePath);
}

void CRTIDome::writeConditionStatus()
{
	int nStatus;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_nCondition = " <<(m_nCondition==UNSAFE?"UNSAFE":"SAFE") << std::endl;
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] m_bSaveConditionStatus = " <<(m_bSaveConditionStatus?"YES":"NO") << std::endl;
	m_sLogFile.flush();
#endif

	if(m_bSaveConditionStatus) {
		getConditionSensorStatus(nStatus);
		if(m_nConditionStatus != nStatus) {
			m_nConditionStatus = nStatus;
			if(m_ConditionStatusfile.is_open())
				m_ConditionStatusfile.close();
			try {
				m_ConditionStatusfile.open(m_sConditionStatusfilePath, std::ios::out |std::ios::trunc);
				if(m_ConditionStatusfile.is_open()) {
					m_ConditionStatusfile << "Safe:" << (nStatus==COND_SAFE?"YES":"NO") << std::endl;
					m_ConditionStatusfile.close();
				}
			}
			catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
				m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Error writing file = " << e.what() << std::endl;
				m_sLogFile.flush();
#endif
				if(m_ConditionStatusfile.is_open())
					m_ConditionStatusfile.close();
			}
		}
	}
}


int CRTIDome::getMACAddress(std::string &MACAddress)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ETH_MAC_ADDRESS << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ETH_MAC_ADDRESS);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	MACAddress.assign(sResp);
	return nErr;
}

int CRTIDome::reconfigureNetwork()
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ETH_RECONFIG << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, m_bNetworkConnected?0x00:ETH_RECONFIG);

	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	return nErr;
}

int CRTIDome::getUseDHCP(bool &bUseDHCP)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_DHCP << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_DHCP);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	bUseDHCP = false;
	if(sResp.size())
		bUseDHCP = (sResp.at(0) == '0'? false: true);
	return nErr;
}

int CRTIDome::setUseDHCP(bool bUseDHCP)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_DHCP << (bUseDHCP?"1":"0") << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_DHCP);
	return nErr;
}

int CRTIDome::getIpAddress(std::string &IpAddress)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_ADDRESS << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_ADDRESS);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	IpAddress.assign(sResp);
	return nErr;
}

int CRTIDome::setIpAddress(std::string IpAddress)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_ADDRESS << IpAddress << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_ADDRESS);
	return nErr;
}

int CRTIDome::getSubnetMask(std::string &subnetMask)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_SUBNET << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_SUBNET);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	subnetMask.assign(sResp);
	return nErr;

}

int CRTIDome::setSubnetMask(std::string subnetMask)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_SUBNET << subnetMask << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_SUBNET);
	return nErr;
}

int CRTIDome::getIPGateway(std::string &IpAddress)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_GATEWAY << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_GATEWAY);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " <<nErr << std::endl;
		m_sLogFile.flush();
#endif
	}
	IpAddress.assign(sResp);
	return nErr;
}

int CRTIDome::setIPGateway(std::string IpAddress)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << IP_GATEWAY << IpAddress << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, IP_GATEWAY);
	return nErr;
}


int	CRTIDome::getActuatorDelay(int &nDelaySeconds)
{

	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ACTUATOR_DELAY << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACTUATOR_DELAY);
	if(nErr) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] ERROR = " << sResp << std::endl;
		m_sLogFile.flush();
#endif
		return nErr;
	}

	try {
		nDelaySeconds = std::stoi(sResp);
	}
	catch(const std::exception& e) {
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] conversion exception = " << e.what() << std::endl;
		m_sLogFile.flush();
#endif
		nDelaySeconds = 0;
	}
	m_nActuatorDelay = nDelaySeconds;
	return nErr;
}

int	CRTIDome::setActuatorDelay(int nDelaySeconds)
{
	int nErr = PLUGIN_OK;
	std::stringstream ssCmd;
	std::string sResp;

	m_nActuatorDelay = nDelaySeconds;

	if(!m_bIsConnected)
		return NOT_CONNECTED;

	ssCmd << ACTUATOR_DELAY << nDelaySeconds  << "#";
	nErr = deviceCommand(ssCmd.str(), sResp, ACTUATOR_DELAY);
	return nErr;

}

int CRTIDome::parseFields(const std::string sResp, std::vector<std::string> &svFields, char cSeparator)
{
	int nErr = PLUGIN_OK;
	std::string sSegment;

#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] sResp = " << sResp << std::endl;
	m_sLogFile.flush();
#endif

	if(sResp.size()==0) {
		return MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}

	std::stringstream ssTmp(sResp);

	svFields.clear();
	// split the string into vector elements
	while(std::getline(ssTmp, sSegment, cSeparator))
	{
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 3
		m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] sSegment = " << sSegment << std::endl;
		m_sLogFile.flush();
#endif
		svFields.push_back(sSegment);
	}

	if(svFields.size()==0) {
		nErr = MAKE_ERR_CODE(PLUGIN_ID, DriverRootInterface::DT_DOME, ERR_CMDFAILED);
	}
#if defined PLUGIN_DEBUG && PLUGIN_DEBUG >= 2
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] Done all good." << std::endl;
	m_sLogFile.flush();
#endif

	return nErr;
}

#ifdef PLUGIN_DEBUG
void CRTIDome::log(std::string sLogString)
{
	m_sLogFile << "["<<getTimeStamp()<<"]"<< " [" << __func__ << "] " << sLogString << std::endl;
	m_sLogFile.flush();

}

const std::string CRTIDome::getTimeStamp()
{
	time_t     now = time(0);
	struct tm  tstruct;
	char       buf[80];
	tstruct = *localtime(&now);
	std::strftime(buf, sizeof(buf), "%Y-%m-%d.%X", &tstruct);

	return buf;
}
#endif
