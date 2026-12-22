// ============================================================
//  Moteur AK45-36 + Arduino Mega + MCP2515 (CS = pin 53)
//  Transmission actionnement via bielle-manivelle
//
//  Commandes : o(on), f(off), i(homing), h(fermeture), e(fin saisie/ouverture), x(STOP), p(print)
//
//  Fonctionnement :
//    - 'o' EnterMotorMode.
//    - 'f' ExitMotorMode.
//    - 'i' HOMING   : approche lente vers PIN_HOME (bouton fin de course (pin 3)) + calage zéro encodeur.
//    - 'h' FERMETURE :
//         1) CAL     : moteur immobile, mesure du couple statique
//         2) SETTLE  : demarre le mouvement à une vitesse constante, mesure le couple due aux frottements du mécanisme (t_ref_moving)
//         3) CLOSING : surveille l'ecart entre le couple mesure (t) et t_ref_moving (t - t_ref_moving)/J = F. Dès que F > F_TARGET_GRASP
//                      de facon soutenue, on considere le contact detecte -> HOLDING.
//         4) HOLDING : asservissement de force → ajuste en continu la position de saisie selon l'ecart entre force mesuree et force cible.
//    - 'e' FIN SAISIE : relâche la saisie puis rampe inverse jusqu'à PIN_HOME.
//    - 'x' STOP GLOBAL : coupe tout, actif pour tous les modes.
//    - 'p' print état.
//
//  Géométrie bielle-manivelle :
//    - Manivelle R = 18.58 mm, entraînée par le moteur (theta = p_out).
//    - Bielle    L = 55.328 mm, force mesurée correspond à la force à son extrémité.
//    - theta = 0   : position OUVERTE (PIN_HOME)  -> POINT MORT, theta = pi  : position FERMEE (fin de course).
//        → A ces deux points:  J(theta) -> 0 : estimation de force instable .
//

=================

// Librairies: 

#include <mcp_can.h>    // pilote CAN
#include <SPI.h>    // protocole de communication Arduino/CAN
#include <math.h>

// Bouton fin de course:
#define PIN_HOME      3   // bouton NO, GND : position ouverte


// ------ Moteur ------

// Moteur MIT AK45-36 : nombre de bits par grandeurs.
#define P_MIN   -12.5f
#define P_MAX    12.5f
#define V_MIN    -6.0f       
#define V_MAX     6.0f       
#define KP_MIN    0.0f
#define KP_MAX  500.0f
#define KD_MIN    0.0f
#define KD_MAX    5.0f
#define T_MIN   -34.0f
#define T_MAX    34.0f

#define LOOP_PERIOD_MS 5    // cadence envoie commande moteur
#define LOG_PERIOD_MS  20   // periode d'impression CSV (50 Hz)



// ------ Limiteurs de pente ------

// Limiter les sauts de valeurs pendant les changements de phases.
// Les valeurs changent progressivement à ces vitesses afin de limiter les changements trop brusque.
#define V_IN_SLEW_MAX  2.5f   // rad/s^2
#define T_IN_SLEW_MAX  3.0f   // N.m/s
#define KP_SLEW_MAX  300.0f   // (N.m/rad)/s
#define KD_SLEW_MAX   30.0f   // (N.m.s/rad)/s
float v_in_target  = 0.0f;
float t_in_target  = 0.0f;
float kp_in_target = 0.0f;
float kd_in_target = 0.0f;



// ------ Paramètres géométrie bielle-manivelle ------

// Géométrie bielle-manivelle :
#define R_CRANK   0.01858f    // m, longueur manivelle
#define L_ROD     0.055328f   // m, longueur bielle

// Valeur min Jacobienne sinon on est trop près des points critiques pour estimer la force par le couple :
#define J_MIN     0.010f      // m -- magnitude min de J en dessous de laquelle
                               // on ne fait plus confiance a une estimation de
                               // force par division (bruit amplifie)
#define FORCE_FILTER_N  40     // moyenne glissante sur d_force

// Calcule de la Jacobienne :
float jacobian(float theta) {
  float s2 = L_ROD*L_ROD - R_CRANK*R_CRANK*sinf(theta)*sinf(theta);
  float s = sqrtf(s2);
  return -R_CRANK * sinf(theta) * (1.0f + (R_CRANK * cosf(theta)) / s);
}

// Version plafonnée de la Jacobienne pour eviter division par 0 :
float jacobian_safe(float theta) {
  float J = jacobian(theta);
  float mag = fabsf(J);
  if (mag < J_MIN) mag = J_MIN;
  return (J >= 0.0f) ? mag : -mag;
}

// Retourne true si on est suffisamment loin des points critiques :
bool force_reliable(float theta) {
  return fabsf(jacobian(theta)) >= J_MIN;
}



// ------ Paramètres fermeture de la main ------

#define HALF_TURN_RAD           3.14159265f // course angulaire en rad
#define KP_CLOSE                37.1f   
#define KD_CLOSE                 5.0f
#define V_CLOSE                  0.3f      // rad/s : vitesse angulaire 
#define FORCE_REF_SAMPLES          20      // nb d'échantillons pour obtenir couple statique
#define SETTLE_MS                 500      // duree de mesure de t_ref_moving → temps que le frottement dynamique du démarrage se stabilisé



// ------ Paramètres détection du contact ------
#define F_TARGET_GRASP         -50.0f      // force cible de préhension en N (négative à cause du signe de J)
#define CONTACT_DEBOUNCE_SAMPLES   4       // nombre d'itérations consécutives où la force mesurée doit dépasser la cible avant de valider un contact
#define END_STROKE_TORQUE_THRESH   0.5f    // N·m utilisé si on atteint la fin de course



// ------ Paramètres maintien ------

#define KP_HOLD                 15.0f     // raideur de maintien choisie pour que le maintien soit plus compliant
#define KD_HOLD                  5.0f
#define T_HOLD_MAX               2.0f     // N·m sécurité
#define T_HOLD_GRIP_FALLBACK     1.0f     // N·m couple fixe si contact detecte en fin de course 

// Ajustement de la position tenue pendant le maintien
#define HOLD_TRIM_PERIOD_MS       100     // pas entre deux itération de la correction en ms
#define HOLD_TRIM_GAIN         0.0003f    // gain proportionnel de correction en rad/N 
#define HOLD_TRIM_MAX_STEP      0.005f    // deplacement max par correction en rad



// ------ Paramètres ouverture et homing ------

// Ouverture :
#define KP_OPEN                15.0f    
#define KD_OPEN                 1.0f
#define V_OPEN                  0.3f    
#define OPEN_TIMEOUT_MS      15000UL

// Homing :
#define KP_HOME                10.0f
#define KD_HOME                 0.5f
#define V_HOME                  0.2f    // approche lente contre le bouton
#define HOME_TIMEOUT_MS      20000UL



// ------ Variables envoyées et recues ------

// Consignes envoyées au moteur:
float p_in  = 0.0f;
float v_in  = 0.0f;
float kp_in = 0.0f;
float kd_in = 0.0f;
float t_in  = 0.0f;

// Valeurs reçues:
float p_out   = 0.0f;
float v_out   = 0.0f;
float t_out   = 0.0f;
float t_filt  = 0.0f;
float T_motor = 0.0f;
uint8_t err_out = 0;

// Couple mesuré = ce commande via Kp/Kd et ce que le mécanisme oppose réellement :
float estimatedLoadTorque() {
  float t_pd = kp_in * (p_in - p_out) + kd_in * (v_in - v_out);
  return t_filt - t_pd;
}



// ------ Filtres ------

// Moyenne glissante sur le couple
#define TORQUE_FILTER_N 5
float torque_buf[TORQUE_FILTER_N] = {0};
int   torque_idx = 0;
bool  torque_buf_full = false;

float filterTorque(float sample) {
  torque_buf[torque_idx] = sample;
  torque_idx = (torque_idx + 1) % TORQUE_FILTER_N;
  if (torque_idx == 0) torque_buf_full = true;
  int n = torque_buf_full ? TORQUE_FILTER_N : torque_idx;
  if (n == 0) return sample;
  float sum = 0;
  for (int i = 0; i < n; i++) sum += torque_buf[i];
  return sum / n;
}


// Moyenne glissante sur la force estimée (via Jacobienne):
float force_buf[FORCE_FILTER_N] = {0};
int   force_idx = 0;
bool  force_buf_full = false;
int   contact_count = 0;

float filterForce(float sample) {
  force_buf[force_idx] = sample;
  force_idx = (force_idx + 1) % FORCE_FILTER_N;
  if (force_idx == 0) force_buf_full = true;
  int n = force_buf_full ? FORCE_FILTER_N : force_idx;
  if (n == 0) return sample;
  float sum = 0;
  for (int i = 0; i < n; i++) sum += force_buf[i];
  return sum / n;
}

// Remet le compteur à 0 quand on quitte la zone fiable:
void resetForceFilter() {
  for (int i = 0; i < FORCE_FILTER_N; i++) force_buf[i] = 0;
  force_idx = 0;
  force_buf_full = false;
  contact_count = 0;
}



// ------ Configuration CAN ------
const int SPI_CS_PIN = 53;    // pin utilisé pour communiquer en SPI avec le CAN
MCP_CAN CAN(SPI_CS_PIN);
const uint32_t MOTOR_CAN_ID = 0x01;   //identification CAN du moteur

// temps de latence entre un envoi et un retour d'une trame CAN:
unsigned long t_cmd_sent  = 0;
unsigned long t_reply_rcv = 0;
unsigned long latency_us  = 0;

// Vérifie bien moteur 'on' pour interdire certaines commandes sinon:
bool motor_on = false;



// ------ Machine à états ------

// Représente les phases distinctes du cycle de préhension
enum GripPhase {
  GRIP_IDLE,
  GRIP_HOMING,
  GRIP_CAL,       // calibration couple statique (moteur immobile)
  GRIP_SETTLE,    // debut du mouvement, mesure t_ref_moving
  GRIP_CLOSING,   // rampe position/vitesse + surveillance de force
  GRIP_HOLDING,   // objet saisi, asservissement de force en continu
  GRIP_OPENING
};
GripPhase grip_phase = GRIP_IDLE;
bool at_home_rest = false;      // True si la main est posée au repos de facon attendue sur PIN_HOME

unsigned long phase_t0     = 0;   //horodatage
float         p_ref_start  = 0.0f;    // position au moment ou la fermeture à commencé
int           cal_count    = 0;   // accumulateur pour la moyenne du couple statique pendant CAL
float         cal_sum      = 0.0f;    
float         t_ref_static = 0.0f;    // référence du couple statique
int           settle_count = 0;     // accumulateur du couple pendant SETTLE
float         settle_sum   = 0.0f;
float         t_ref_moving = 0.0f;   // reference de couple en mouvement utilisé pendant CLOSING
float         p_hold_lock  = 0.0f;    // poisition que le moteur veut tenir pendant holding (updateHolding() ajuste pas à pas cette position)
float         max_abs_load_couple = 0.0f;  // pic max du couple observé → sécurité fin de course

// Variables globales recalculées à cahque itération (pour tracer les courbes)
float g_J_now  = 0.0f;
float g_dforce = 0.0f;
bool  g_fiable = false;
unsigned long last_log_ms = 0;

bool  hold_is_force_based = false;    // True si on entre en holding, false si fin de course
float F_hold_target = 0.0f;   // force cible pendant le maintien
float T_hold_target = 0.0f;   // couple fixe si fin de course

// Prototypes des fonctions (définis plus bas)
unsigned int float_to_uint(float x, float x_min, float x_max, float bits);
float uint_to_float(unsigned int x_int, float x_min, float x_max, int bits);
void pack_cmd();
bool unpack_reply();
void EnterMotorMode();
void ExitMotorMode();
void Zero();
void startHoming();
void updateHoming();
void startClosing();
void updateClosing();
void updateHolding();
void startOpening();
void updateOpening();
void globalStop(const __FlashStringHelper* reason);
void printState();
bool checkEmergencyStop();





// ====== setup() ======

// Ouvre la liaisaison série USB à 115200 bauds:

void setup() {
  Serial.begin(115200);
  pinMode(PIN_HOME, INPUT_PULLUP);    // low quand bouton fin de course pressé
  delay(500);   // temps initialisation système
  Serial.println(F("'x' = STOP d'urgence"));
  Serial.println(F("Attente init CAN..."));   // messages informatifs

  // Initialisation MCP2515:

  while (CAN_OK != CAN.begin(MCP_ANY, CAN_1000KBPS, MCP_8MHZ)) {
    Serial.println(F("CAN init FAIL - retry 3s"));
    delay(3000);
  }
  CAN.setMode(MCP_NORMAL);
  Serial.println(F("CAN OK"));
  Serial.println(F("Commandes : o=on f=off i=homing h=fermeture(saisie) e=ouvre x=STOP p=print"));

  // si bouton pressé au démarrage 26 état normal:
  if (digitalRead(PIN_HOME) == LOW) {
    at_home_rest = true;
    Serial.println(F("PIN_HOME deja actif au demarrage : main consideree en position ouverte."));
  }
}



// ====== globakStop() ======

// Remet toutes les consignes à 0
void globalStop(const __FlashStringHelper* reason) {
  p_in  = 0.0f;
  v_in  = 0.0f;  v_in_target  = 0.0f;
  kp_in = 0.0f;  kp_in_target = 0.0f;
  kd_in = 0.0f;  kd_in_target = 0.0f;
  t_in  = 0.0f;  t_in_target  = 0.0f;

  // On force une future initialisation:

  grip_phase    = GRIP_IDLE;
  at_home_rest  = false;

  // Sortie du mode moteur:
  if (motor_on) {
    ExitMotorMode();
    motor_on = false;
  }

  Serial.print(F("!!! STOP !!!: "));
  Serial.println(reason);
}



// ====== checkEmergencyStop() ======

// Lit état bouton:
bool checkEmergencyStop() {
  bool homePin = (digitalRead(PIN_HOME) == LOW);

  if (!homePin) {
    at_home_rest = false;
    return false;
  }

  // Deux cas ok si bouton pressé:

  if (grip_phase == GRIP_HOMING || grip_phase == GRIP_OPENING) return false;    // cas 1: on cherhce bouton
  if (at_home_rest) return false;   // cas 2: on est posé dessus au repos

  // Déclenche arrêt urgence:

  globalStop(F("bouton HOME (pin3) declenche de maniere inattendue"));
  return true;
}



// ====== loop() ======

// Vérifie si pas arrêt déclenché:

void loop() {
  if (checkEmergencyStop()) {
    delay(LOOP_PERIOD_MS);
    return;
  }

  if (Serial.available() > 0) {   // caractère en attente de lecture sur le port série ?
    char rc = Serial.read();    // lit un caractère
    if (rc == '\n' || rc == '\r') goto send;

    Serial.print(F("CMD: ")); Serial.println(rc);

    // les séécurités avant chaque commande:
    switch (rc) {
      case 'o': EnterMotorMode(); motor_on = true;  break;
      case 'f': ExitMotorMode();  motor_on = false; break;

      case 'i': if (motor_on && grip_phase == GRIP_IDLE) startHoming();
                else Serial.println(F("Impossible (moteur OFF ou cycle en cours)")); break;

      case 'h': if (motor_on && grip_phase == GRIP_IDLE) startClosing();
                else Serial.println(F("Impossible (moteur OFF ou cycle en cours)")); break;

      case 'e': if (motor_on && grip_phase == GRIP_HOLDING) startOpening();
                else Serial.println(F("Impossible (pas en HOLD : rien a relacher)")); break;

      case 'x': globalStop(F("STOP manuel (touche x)")); break;

      case 'p': printState(); break;
    }
  }

  // Appel la fonction de mise à jour correspondant à la phase active: 

  send:
  switch (grip_phase) {
    case GRIP_HOMING:      updateHoming();  break;
    case GRIP_CAL:
    case GRIP_SETTLE:
    case GRIP_CLOSING:     updateClosing(); break;
    case GRIP_HOLDING:     updateHolding(); break;
    case GRIP_OPENING:     updateOpening(); break;
    default: break;
  }

  // Limiteur de pente:

  {
    float max_step_v = V_IN_SLEW_MAX * (LOOP_PERIOD_MS / 1000.0f);    // déplacement max autorisé
    if (v_in < v_in_target) v_in = min(v_in_target, v_in + max_step_v);   // si valeur en dessous on l'augmente sans dépasser cible
    else if (v_in > v_in_target) v_in = max(v_in_target, v_in - max_step_v);

    float max_step_t = T_IN_SLEW_MAX * (LOOP_PERIOD_MS / 1000.0f);
    if (t_in < t_in_target) t_in = min(t_in_target, t_in + max_step_t);
    else if (t_in > t_in_target) t_in = max(t_in_target, t_in - max_step_t);

    float max_step_kp = KP_SLEW_MAX * (LOOP_PERIOD_MS / 1000.0f);
    if (kp_in < kp_in_target) kp_in = min(kp_in_target, kp_in + max_step_kp);
    else if (kp_in > kp_in_target) kp_in = max(kp_in_target, kp_in - max_step_kp);

    float max_step_kd = KD_SLEW_MAX * (LOOP_PERIOD_MS / 1000.0f);
    if (kd_in < kd_in_target) kd_in = min(kd_in_target, kd_in + max_step_kd);
    else if (kd_in > kd_in_target) kd_in = max(kd_in_target, kd_in - max_step_kd);
  }

  // Envoi commande CAN : 
  t_cmd_sent = micros();  // horodatage avant envoi
  pack_cmd(); // encode et envoie la trame CAN

  //Attend réponse moteur:

  unsigned long wait_start = micros();
  bool got_reply = false;
  while (micros() - wait_start < 2000UL) {
    if (CAN_MSGAVAIL == CAN.checkReceive()) {   // vérifie si message arrivé dans MCP2515
      t_reply_rcv = micros();
      got_reply = unpack_reply();
      break;
    }
  }

  // Si une réponse est recu calcule latence et met àjour t_filt, si pas de réponse ancienne  valeur:
  if (got_reply) {
    latency_us = t_reply_rcv - t_cmd_sent;
    t_filt = filterTorque(t_out);
  }

  // Calcul de la force estimee :
  g_J_now  = jacobian(p_out);
  g_fiable = force_reliable(p_out);
  if (g_fiable) {
    float d_couple = estimatedLoadTorque() - t_ref_moving;
    g_dforce = d_couple / jacobian_safe(p_out);
  }

  // Log CSV:

  {
    unsigned long now = millis();
    if (now - last_log_ms >= LOG_PERIOD_MS) {
      last_log_ms = now;
      const char* phase_name;
      switch (grip_phase) {
        case GRIP_HOMING:  phase_name = "HOMING";  break;
        case GRIP_CAL:     phase_name = "CAL";     break;
        case GRIP_SETTLE:  phase_name = "SETTLE";  break;
        case GRIP_CLOSING: phase_name = "CLOSING"; break;
        case GRIP_HOLDING: phase_name = "HOLDING"; break;
        case GRIP_OPENING: phase_name = "OPENING"; break;
        default:            phase_name = "IDLE";    break;
      }
      Serial.print(F("LOG,"));
      Serial.print(now);          Serial.print(',');
      Serial.print(phase_name);   Serial.print(',');
      Serial.print(p_in, 4);      Serial.print(',');
      Serial.print(p_out, 4);     Serial.print(',');
      Serial.print(v_in, 4);      Serial.print(',');
      Serial.print(v_out, 4);     Serial.print(',');
      Serial.print(t_out, 4);     Serial.print(',');
      Serial.print(t_filt, 4);    Serial.print(',');
      Serial.print(t_in, 4);      Serial.print(',');
      Serial.print(g_J_now, 5);   Serial.print(',');
      Serial.print(g_dforce, 3);  Serial.print(',');
      Serial.println(g_fiable ? 1 : 0);
    }
  }

  // Cadense de la boucle:
  delay(LOOP_PERIOD_MS);
}

// ====== startHoming() ======

// Note heure départ et position:
void startHoming() {
  grip_phase   = GRIP_HOMING;
  phase_t0     = millis();
  p_ref_start  = p_out;

  kp_in_target = KP_HOME;
  kd_in_target = KD_HOME;
  t_in_target  = 0.0f;
  v_in_target  = -V_HOME;

  Serial.println(F("--- HOMING START (recherche PIN_HOME) ---"));
}

// Retour position initiale :

void updateHoming() {
  unsigned long dt_ms = millis() - phase_t0;
  p_in = p_ref_start - V_HOME * (dt_ms / 1000.0f);

  // Bouton fin de course déclenché → encodeur moteur redéfinit à 0 et toutes les consignes à 0:
  if (digitalRead(PIN_HOME) == LOW) {
    Zero();
    p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
    kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
    t_in = 0.0f; t_in_target = 0.0f;
    grip_phase = GRIP_IDLE;
    at_home_rest = true;
    Serial.println(F("--- HOMING OK : position ouverte = 0 ---"));
    return;
  }

  // Si 20s sans touché bouton on abandonne:
  if (dt_ms > HOME_TIMEOUT_MS) {
    p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
    kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
    t_in = 0.0f; t_in_target = 0.0f;
    grip_phase = GRIP_IDLE;
    Serial.println(F("--- HOMING TIMEOUT : PIN_HOME non atteint, verifier montage ---"));
  }
}

// ====== startClosing() and updateClosing() ======

// Remet tout à mais moteur toujours on :

void startClosing() {
  grip_phase = GRIP_CAL;
  phase_t0   = millis();
  cal_count  = 0;
  cal_sum    = 0.0f;
  resetForceFilter();
  max_abs_load_couple = 0.0f;

  p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
  kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
  t_in = 0.0f; t_in_target = 0.0f;

  Serial.println(F("--- FERMETURE START (calibration couple statique) ---"));
  Serial.print(F("Force cible = ")); Serial.print(F_TARGET_GRASP,1); Serial.println(F(" N"));
}

// CAL : moteur immobile on accumule t_out après FORCE8REF SAMPLE (nb echantillons), on bascule en SETTLE:

void updateClosing() {
  unsigned long now   = millis();
  unsigned long dt_ms = now - phase_t0;

  if (grip_phase == GRIP_CAL) {
    cal_sum += t_out;
    cal_count++;

    if (cal_count >= FORCE_REF_SAMPLES) {
      t_ref_static = cal_sum / (float)cal_count;
      p_ref_start  = p_out;
      p_in         = p_out;

      kp_in_target = KP_CLOSE;
      kd_in_target = KD_CLOSE;
      v_in_target  = V_CLOSE;
      t_in_target  = 0.0f;

      phase_t0     = now;
      settle_count = 0;
      settle_sum   = 0.0f;
      grip_phase   = GRIP_SETTLE;

      Serial.print(F("Couple statique de ref = ")); Serial.print(t_ref_static,3);
      Serial.println(F(" N.m"));
      Serial.println(F("--- FERMETURE: mouvement demarre (settle) ---"));
    }
    return;
  }

  // SETTLE et CLOSING : augmentation progressive de la position:

  p_in += v_in * (LOOP_PERIOD_MS / 1000.0f);

  // SETTLE : mouvmeent commence mais pas de surveillance du contact (J trop faible) et calcule de t_ref_moving:

  if (grip_phase == GRIP_SETTLE) {
    settle_sum += estimatedLoadTorque();
    settle_count++;

    if (dt_ms >= SETTLE_MS) {
      t_ref_moving = settle_sum / (float)settle_count;
      phase_t0   = now;
      grip_phase = GRIP_CLOSING;

      Serial.print(F("Couple de reference en mouvement = ")); Serial.print(t_ref_moving,3);
      Serial.println(F(" N.m"));
      Serial.println(F("--- FERMETURE: surveillance force active ---"));
    }
    return;
  }

  // CLOSING : main se ferme jusqu'à ce qu'il y ait contact puis fige position actuel → transition HOLDING:
  float J_now  = jacobian(p_out);
  bool  fiable = force_reliable(p_out);

  float d_couple    = estimatedLoadTorque() - t_ref_moving;
  if (fabs(d_couple) > max_abs_load_couple) max_abs_load_couple = fabs(d_couple);
  float d_force_raw = fiable ? (d_couple / J_now) : 0.0f;
  float d_force     = fiable ? filterForce(d_force_raw) : 0.0f;
  if (!fiable) resetForceFilter();

  g_J_now  = J_now;
  g_dforce = d_force;
  g_fiable = fiable;

  bool over_thresh_now = fiable && (fabs(d_force) >= fabs(F_TARGET_GRASP));
  if (over_thresh_now) contact_count++; else contact_count = 0;
  bool contact_detected = (contact_count >= CONTACT_DEBOUNCE_SAMPLES);

  if (contact_detected) {
    p_hold_lock          = p_out;
    hold_is_force_based  = true;
    F_hold_target         = F_TARGET_GRASP;

    kp_in_target = KP_HOLD;
    kd_in_target = KD_HOLD;
    v_in_target  = 0.0f;
    t_in_target  = 0.0f;

    grip_phase = GRIP_HOLDING;
    phase_t0   = now;

    Serial.print(F("--- CONTACT DETECTE (d_force="));
    Serial.print(d_force,3);
    Serial.println(F(" N) : passage en asservissement de maintien ---"));
    return;
  }

  float dp = p_out - p_ref_start;
  if (fabs(dp) >= HALF_TURN_RAD) {    // si aucun contact déteté vérfie si on a parcouru toute la course
    float d_couple_end = estimatedLoadTorque() - t_ref_moving;
    float d_couple_decision = fmaxf(fabs(d_couple_end), max_abs_load_couple);

    if (d_couple_decision >= END_STROKE_TORQUE_THRESH) {
      float grip_sign = (d_couple_end != 0.0f) ? ((d_couple_end > 0) ? 1.0f : -1.0f) : 1.0f;

      p_hold_lock          = p_out;
      kp_in_target          = KP_HOLD;
      kd_in_target          = KD_HOLD;
      v_in_target          = 0.0f;
      hold_is_force_based  = false;
      T_hold_target         = constrain(grip_sign * T_HOLD_GRIP_FALLBACK, -T_HOLD_MAX, T_HOLD_MAX);
      t_in_target            = T_hold_target;

      grip_phase = GRIP_HOLDING;
      phase_t0   = now;

      Serial.print(F("--- FIN DE COURSE avec OBJET (d_couple_end="));
      Serial.print(d_couple_end,3);
      Serial.println(F(" N.m) : MAINTIEN COMPLIANT (couple fallback) ---"));
    } else {
      p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
      kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
      t_in = 0.0f; t_in_target = 0.0f;
      grip_phase = GRIP_IDLE;
      Serial.print(F("--- FERMETURE END : demi-tour atteint, main vide (d_couple_end="));
      Serial.print(d_couple_end,3);
      Serial.println(F(" N.m) ---"));
    }
  }
}



// ====== updateHolding() ======

void updateHolding() {
  kp_in_target = KP_HOLD;
  kd_in_target = KD_HOLD;
  v_in_target  = 0.0f;

  if (hold_is_force_based) {
    bool fiable = force_reliable(p_out);

    static unsigned long last_trim = 0;
    unsigned long now = millis();
    if (fiable && (now - last_trim >= HOLD_TRIM_PERIOD_MS)) {
      last_trim = now;

      float J_safe   = jacobian_safe(p_out);
      float d_couple = estimatedLoadTorque() - t_ref_moving;
      float F_est    = d_couple / J_safe;

      float target_mag = fabs(F_hold_target);
      float est_mag     = fabs(F_est);
      float deficit     = target_mag - est_mag;   // >0 : pas assez de force, avancer

      float dp_trim = constrain(HOLD_TRIM_GAIN * deficit, -HOLD_TRIM_MAX_STEP, HOLD_TRIM_MAX_STEP);
      p_hold_lock += dp_trim;
      p_hold_lock = constrain(p_hold_lock, 0.0f, HALF_TURN_RAD);
    }

    p_in = p_hold_lock;
    t_in_target = 0.0f;   // tout passe par Kp/Kd
  } else {
    p_in = p_hold_lock;
    t_in_target = T_hold_target;
  }

  static unsigned long last_print = 0;
  if (millis() - last_print > 500) {
    last_print = millis();
    if (hold_is_force_based) {
      Serial.print(F("HOLD (asservi) actif : F_cible=")); Serial.print(F_hold_target,1);
      Serial.print(F(" N | d_force="));
      Serial.print(g_dforce,3);
      Serial.print(F(" N | p_hold_lock=")); Serial.print(p_hold_lock,4);
      Serial.print(F(" | t_out=")); Serial.print(t_out,3);
      Serial.println(F(" N.m"));
    } else {
      Serial.print(F("HOLD (couple fallback, fin de course) actif : t_in=")); Serial.print(t_in,3);
      Serial.print(F(" N.m | t_out=")); Serial.print(t_out,3);
      Serial.println(F(" N.m"));
    }
  }
}



// ====== Ouverture ======

void startOpening() {
  grip_phase  = GRIP_OPENING;
  phase_t0    = millis();
  p_ref_start = p_out;

  kp_in_target = KP_OPEN;
  kd_in_target = KD_OPEN;
  v_in_target  = -V_OPEN;
  t_in_target  = 0.0f;

  Serial.println(F("--- FIN DE SAISIE : relache + retour position ouverte ---"));
}

void updateOpening() {
  unsigned long dt_ms = millis() - phase_t0;
  p_in = p_ref_start - V_OPEN * (dt_ms / 1000.0f);

  if (digitalRead(PIN_HOME) == LOW) {
    Zero();
    p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
    kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
    t_in = 0.0f; t_in_target = 0.0f;
    grip_phase = GRIP_IDLE;
    at_home_rest = true;
    Serial.println(F("--- OUVERTURE OK : main grande ouverte, position = 0 ---"));
    return;
  }
  if (dt_ms > OPEN_TIMEOUT_MS) {
    p_in = 0.0f; v_in = 0.0f; v_in_target = 0.0f;
    kp_in = 0.0f; kd_in = 0.0f; kp_in_target = 0.0f; kd_in_target = 0.0f;
    t_in = 0.0f; t_in_target = 0.0f;
    grip_phase = GRIP_IDLE;
    Serial.println(F("--- OUVERTURE TIMEOUT : PIN_HOME non atteint, verifier montage ---"));
  }
}



// ====== printState() ======

// Impression des variables d'intérêts:

void printState() {
  Serial.println(F("--- ETAT ---"));
  Serial.print(F("  t_consigne  : ")); Serial.print(t_in, 3); Serial.println(F(" N.m"));
  Serial.print(F("  t_mesure    : ")); Serial.print(t_out,3); Serial.println(F(" N.m"));
  Serial.print(F("  t_filtre    : ")); Serial.print(t_filt,3);Serial.println(F(" N.m"));
  Serial.print(F("  vitesse     : ")); Serial.print(v_out,3); Serial.println(F(" rad/s"));
  Serial.print(F("  position    : ")); Serial.print(p_out,3); Serial.println(F(" rad"));
  Serial.print(F("  J(theta)    : ")); Serial.print(jacobian(p_out),4); Serial.println(F(" m/rad"));
  Serial.print(F("  temperature : ")); Serial.print(T_motor,1); Serial.println(F(" C"));
  Serial.print(F("  latence CAN : ")); Serial.print(latency_us); Serial.println(F(" us"));
  Serial.print(F("  erreur      : ")); Serial.println(err_out);
  Serial.print(F("  Kp=")); Serial.print(kp_in);
  Serial.print(F("  Kd=")); Serial.println(kd_in);
  Serial.print(F("  PIN_HOME=")); Serial.println(digitalRead(PIN_HOME) == LOW ? F("ACTIF") : F("libre"));

  Serial.print(F("  Phase prehension : "));
  switch (grip_phase) {
    case GRIP_IDLE:    Serial.println(F("IDLE")); break;
    case GRIP_HOMING:  Serial.println(F("HOMING")); break;
    case GRIP_CAL:     Serial.println(F("CAL")); break;
    case GRIP_SETTLE:  Serial.println(F("SETTLE")); break;
    case GRIP_CLOSING: Serial.println(F("CLOSING")); break;
    case GRIP_HOLDING:
      Serial.print(F("HOLDING ("));
      Serial.print(hold_is_force_based ? F("asservi") : F("couple fallback"));
      Serial.println(F(")"));
      break;
    case GRIP_OPENING: Serial.println(F("OPENING")); break;
  }
}



// ====== Fonctions CAN ======

void EnterMotorMode() {
  byte buf[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFC};
  CAN.sendMsgBuf(MOTOR_CAN_ID, 0, 8, buf);
  Serial.println(F("-> EnterMotorMode"));
}

void ExitMotorMode() {
  byte buf[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFD};
  CAN.sendMsgBuf(MOTOR_CAN_ID, 0, 8, buf);
  Serial.println(F("-> ExitMotorMode"));
}

void Zero() {
  byte buf[8] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFE};
  CAN.sendMsgBuf(MOTOR_CAN_ID, 0, 8, buf);
  Serial.println(F("-> SetZero"));
}



// ====== pack_cmd() ======

// Encoder et envoyer une commande:

void pack_cmd() {
  byte buf[8];
  float p_des = constrain(p_in,  P_MIN,  P_MAX);
  float v_des = constrain(v_in,  V_MIN,  V_MAX);
  float kp    = constrain(kp_in, KP_MIN, KP_MAX);
  float kd    = constrain(kd_in, KD_MIN, KD_MAX);
  float t_ff  = constrain(t_in,  T_MIN,  T_MAX);

  unsigned int p_int  = float_to_uint(p_des, P_MIN,  P_MAX,  16);
  unsigned int v_int  = float_to_uint(v_des, V_MIN,  V_MAX,  12);
  unsigned int kp_int = float_to_uint(kp,    KP_MIN, KP_MAX, 12);
  unsigned int kd_int = float_to_uint(kd,    KD_MIN, KD_MAX, 12);
  unsigned int t_int  = float_to_uint(t_ff,  T_MIN,  T_MAX,  12);

  buf[0] = p_int  >> 8;
  buf[1] = p_int  & 0xFF;
  buf[2] = v_int  >> 4;
  buf[3] = ((v_int  & 0xF) << 4) | (kp_int >> 8);
  buf[4] = kp_int & 0xFF;
  buf[5] = kd_int >> 4;
  buf[6] = ((kd_int & 0xF) << 4) | (t_int >> 8);
  buf[7] = t_int  & 0xFF;

  CAN.sendMsgBuf(MOTOR_CAN_ID, 0, 8, buf);
}



// ====== unpack_reply() ======

// Lit la trame CAN recue:

bool unpack_reply() {
  byte len = 0;
  byte buf[8];
  long unsigned int canId;
  CAN.readMsgBuf(&canId, &len, buf);
  if (len < 6) return false;
  
  // Décodage:

  unsigned int p_int = ((unsigned int)buf[1] << 8) | buf[2];
  unsigned int v_int = ((unsigned int)buf[3] << 4) | (buf[4] >> 4);
  unsigned int i_int = (((unsigned int)buf[4] & 0xF) << 8) | buf[5];

  p_out   = uint_to_float(p_int, P_MIN, P_MAX, 16);
  v_out   = uint_to_float(v_int, V_MIN, V_MAX, 12);
  t_out   = uint_to_float(i_int, T_MIN, T_MAX, 12);
  T_motor = (len >= 7) ? (float)buf[6] - 40.0f : 0.0f;
  err_out = (len >= 8) ? buf[7] : 0;

  return true;
}



// ====== Fonctions conversion float/entier ======

unsigned int float_to_uint(float x, float x_min, float x_max, float bits) {
  float span   = x_max - x_min;
  float offset = x - x_min;
  if (bits == 12.0f) return (unsigned int)(offset * 4095.0f / span + 0.5f);
  if (bits == 16.0f) return (unsigned int)(offset * 65535.0f / span + 0.5f);
  return 0;
}

float uint_to_float(unsigned int x_int, float x_min, float x_max, int bits) {
  float span = x_max - x_min;
  if (bits == 12) return (float)x_int * span / 4095.0f + x_min;
  if (bits == 16) return (float)x_int * span / 65535.0f + x_min;
  return 0.0f;
}
}
