//  NTP and location functions

String getIPlocation() { // Using ip-api.com to discover public IP's location and timezone
  WiFiClient wifi;
  HTTPClient http;
  static const char URL[] PROGMEM = "http://ip-api.com/json";
  String payload;
  http.setUserAgent(UserAgent);
  if (!http.begin(wifi, URL)) {
#ifdef SYSLOG
    syslog.log(F("getIPlocation HTTP failed"));
#endif
    OUT.println(F("getIPlocation: HTTP failed"));
  } else {
    int stat = http.GET();
    if (stat == HTTP_CODE_OK) {
      payload = http.getString();
      DynamicJsonBuffer jsonBuffer;
      JsonObject& root = jsonBuffer.parseObject(payload);
      if (root.success()) {
        String isp = root["isp"];
        String region = root["regionName"];
        String country = root["countryCode"];
        String tz = root["timezone"];
        String zip = root["zip"];
        timezone = tz;
        countryCode = country;
        http.end();
#ifdef SYSLOG
        syslog.logf("getIPlocation: %s, %s, %s, %s",
                    isp.c_str(), region.c_str(), country.c_str(), tz.c_str());
#endif
        OUT.println(PSTR("getIPlocation: ") + isp + PSTR(", ")
                    + region + PSTR(", ") + country + PSTR(", ") + tz);
        return zip;
      } else {
#ifdef SYSLOG
        syslog.log(F("getIPlocation JSON parse failed"));
        syslog.log(payload);
#endif
        OUT.println(F("getIPlocation: JSON parse failed!"));
        OUT.println(payload);
      }
    } else {
#ifdef SYSLOG
      syslog.logf("getIPlocation failed, GET reply %d", stat);
#endif
      OUT.printf_P(PSTR("getIPlocation: GET reply %d\r\n"), stat);
    }
  }
  http.end();
  delay(1000);
  return String();  // FIX: Funktion hatte am Ende kein return
} // getIPlocation

int getOffset(const String tz) { // using timezonedb.com, return offset for zone name
  WiFiClient wifi;
  HTTPClient http;
//  String URL = PSTR("http://api.timezonedb.com/v2/list-time-zone?key=")
//               + tzKey + PSTR("&format=json&zone=") + tz;
  String URL = PSTR("http://api.timezonedb.com/v2.1/get-time-zone?key=")
               + tzKey + PSTR("&format=json&by=zone&country=") + countryCode + PSTR("&zone=") + tz;
  
  String payload;
  int stat = -1;  // FIX: war nicht initialisiert
  http.setUserAgent(UserAgent);
  http.setTimeout(4000);
  if (!http.begin(wifi, URL)) {
#ifdef SYSLOG
    syslog.log(F("getOffset HTTP failed"));
#endif
    OUT.println(F("getOffset: HTTP failed"));
  } else {
    stat = http.GET();
    if (stat == HTTP_CODE_OK) {
      payload = http.getString();
      DynamicJsonBuffer jsonBuffer;
      JsonObject& root = jsonBuffer.parseObject(payload);
      if (root.success()) {
       // JsonObject& zones = root["zones"][0];
       // offset = zones["gmtOffset"];
       const char* st = root["status"];
       if (st && strcmp(st, "OK") == 0) {  // FIX: FAILED-Antwort nicht als Offset 0 werten
         offset = root["gmtOffset"];
         OUT.println(PSTR("getOffset: ") + String(offset));
       } else {
         stat = -2;
         OUT.println(F("getOffset: API status not OK"));
         OUT.println(payload);
       }
      } else {
#ifdef SYSLOG
        syslog.log(F("getOffset JSON parse failed"));
        syslog.log(payload);
#endif
        stat = -3;  // FIX: ungueltiges JSON ist kein Erfolg
        OUT.println(F("getOffset: JSON parse failed!"));
        OUT.println(payload);
      }
    } else {
#ifdef SYSLOG
      syslog.logf("getOffset failed, GET reply %d", stat);
#endif
      OUT.printf_P(PSTR("getOffset: GET reply %d\r\n"), stat);
    }
  }
  http.end();
  return stat;
} // getOffset

bool setNTP(const String tz) {  // returns true on success; max. 3 attempts, duration depends on HTTP connect/DNS timeouts
  int stat = -1;
  for (uint8_t i = 0; i < 3 && stat != HTTP_CODE_OK; i++) {  // FIX: begrenzte Versuche statt Endlosschleife
    stat = getOffset(tz);
    if (stat != HTTP_CODE_OK) delay(1000);
  }
  if (stat != HTTP_CODE_OK) {
    OUT.println(F("setNTP: timezone lookup failed, keeping old setting, retry in 10 min"));
    TWOAM = time(nullptr) + 600;
    return false;
  }
  OUT.print(F("setNTP: configure NTP ..."));
  configTime(offset, 0, PSTR("2.pool.ntp.org"), PSTR("1.pool.ntp.org"));
  for (uint8_t n = 0; n < 15 && time(nullptr) < (30UL * 365 * 24 * 60 * 60); n++) {  // FIX: begrenzt
    delay(1000);
    OUT.print(F("."));
  }
  if (time(nullptr) < (30UL * 365 * 24 * 60 * 60)) {
    OUT.println(F(" no NTP time yet"));
    TWOAM = time(nullptr) + 600;
    return false;
  }
  OUT.println(F(" OK"));
  time_t now = time(nullptr);
  struct tm * calendar;
  calendar = localtime(&now);
  calendar->tm_mday++;    // next check: tomorrow ...
  calendar->tm_hour = 4;  // ... at 04:00 (after the DST switch at 02:00/03:00)
  calendar->tm_min = 0;
  calendar->tm_sec = 0;
  calendar->tm_isdst = -1;
  TWOAM = mktime(calendar);
  String t = ctime(&TWOAM);
  t.trim();
  OUT.print(F("setNTP: next timezone check @ "));
  OUT.println(t);
  pNow = -10; // force complete redraw of the clock display after (re)configuring time
  pHH = -10;
#ifdef SYSLOG
  syslog.logf("setNTP: %s (%d)", timezone.c_str(), int(offset / 3600));
#endif
  return true;
} // setNTP
