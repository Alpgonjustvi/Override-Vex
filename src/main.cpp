#include "main.h"

// Chassis constructor
ez::Drive chassis(
    // These are your drive motors, the first motor is used for sensing!
    {-7, 8},  // Left Chassis Ports (negative port will reverse it!)
    {-4, 5},  // Right Chassis Ports (negative port will reverse it!)

    6,     // IMU Port
    3.25,  // Wheel Diameter (Remember, 4" wheels without screw holes are actually 4.125!)
    360);  // Wheel RPM = cartridge * (motor gear / wheel gear)

pros::MotorGroup Cascade({-10, 3}, pros::MotorGears::blue);
pros::Motor Cascade_Tracking(3, pros::MotorGears::blue);
pros::Motor Toggle(2, pros::MotorGears::blue);
pros::adi::DigitalOut Claw('A');
bool claw_state = false;
double limit;

void print_selected_auton_to_controller() {
  if (ez::as::auton_selector.auton_count <= 0) return;

  // auton_name içinde "\n\n..." açıklama kısmı olabilir; ilk satırı al
  std::string raw_name = ez::as::auton_selector.Autons[ez::as::auton_selector.auton_page_current].Name;
  size_t newline_pos = raw_name.find('\n');
  std::string short_name = (newline_pos == std::string::npos) ? raw_name : raw_name.substr(0, newline_pos);

  // Kumanda satırına sığması için 16 karaktere kırp ve satırı temizle
  if (short_name.length() > 16) {
    short_name = short_name.substr(0, 16);
  }

  master.clear_line(2);
  pros::delay(50);
  master.print(2, 0, "%-16s", short_name.c_str());
}

/*
// Otonom sırasında setpoint ve real_output değerlerini >>key:value; formatında basar
volatile bool auton_running = false;

void odom_plot_task() {
  while (true) {
    if (pros::competition::is_autonomous() && auton_running) {
      double setpoint = 0.0;
      double real_output = 0.0;
      bool active_motion = false;

      if (chassis.drive_mode_get() == ez::TURN) {
        setpoint = chassis.turnPID.target_get();
        real_output = chassis.odom_theta_get();
        active_motion = true;
      } else if (chassis.drive_mode_get() == ez::DRIVE) {
        // İleri/geri sürüşte ortalama sensör mesafesi (inç)
        setpoint = chassis.forward_drivePID.target_get();
        real_output = (chassis.drive_sensor_left() + chassis.drive_sensor_right()) / 2.0;
        active_motion = true;
      } else if (chassis.drive_mode_get() == ez::SWING) {
        setpoint = chassis.swingPID.target_get();
        real_output = chassis.odom_theta_get();
        active_motion = true;
      }

      if (active_motion) {
        printf(">>setpoint:%.2f,real_output:%.2f;\n", setpoint, real_output);
      }
    }

    pros::delay(25);
  }
}
pros::Task odomPlotTask(odom_plot_task);
*/

// normalde havadan 5 cm yukarda
void initialize() {
  ez::ez_template_print();

  // Robot açıldığı anı 0 olarak kaydet (otonom ve teleop boyunca geçerli kalır)
  Cascade.tare_position_all();
  Cascade.set_brake_mode_all(pros::E_MOTOR_BRAKE_HOLD);

  pros::delay(500);

  chassis.opcontrol_curve_buttons_toggle(false);
  chassis.opcontrol_drive_activebrake_set(0.0);
  chassis.opcontrol_curve_default_set(0.0, 0.0);

  default_constants();

  ez::as::auton_selector.autons_add({
      {"Drive\n\nDrive forward and come back", drive_example},
      {"UrazA\n\n***", urazA},
      {"UrazB\n\n****", urazB},
      {"Turn\n\nTurn 3 times.", turn_example},
      {"Drive and Turn\n\nDrive forward, turn, come back", drive_and_turn},
      {"Drive and Turn\n\nSlow down during drive", wait_until_change_speed},
      {"Swing Turn\n\nSwing in an 'S' curve", swing_example},
      {"Motion Chaining\n\nDrive forward, turn, and come back, but blend everything together :D", motion_chaining},
      {"Combine all 3 movements", combining_movements},
      {"Interference\n\nAfter driving forward, robot performs differently if interfered or not", interfered_example},
      {"Simple Odom\n\nThis is the same as the drive example, but it uses odom instead!", odom_drive_example},
      {"Pure Pursuit\n\nGo to (0, 30) and pass through (6, 10) on the way.  Come back to (0, 0)", odom_pure_pursuit_example},
      {"Pure Pursuit Wait Until\n\nGo to (24, 24) but start running an intake once the robot passes (12, 24)", odom_pure_pursuit_wait_until_example},
      {"Boomerang\n\nGo to (0, 24, 45) then come back to (0, 0, 0)", odom_boomerang_example},
      {"Boomerang Pure Pursuit\n\nGo to (0, 24, 45) on the way to (24, 24) then come back to (0, 0, 0)", odom_boomerang_injected_pure_pursuit_example},
      {"Measure Offsets\n\nThis will turn the robot a bunch of times and calculate your offsets for your tracking wheels.", measure_offsets},
  });

  chassis.initialize();
  ez::as::initialize();
  ez::as::auton_selector.auton_page_current = 0;
  ez::as::auton_selector.selected_auton_print();
  print_selected_auton_to_controller();
  master.rumble(chassis.drive_imu_calibrated() ? "." : "---");
}

void lower_arm_to_bottom() {
  const int down_speed = -97;  // Aşağı yön negatif (DIGITAL_L2 ile aynı yönde)
  const int timeout_ms = 2400;
  int elapsed_ms = 0;

  // Zaten 0 veya altındaysa hareket ettirme
  if (Cascade_Tracking.get_position() <= 0) {
    Cascade.brake();
    return;
  }

  Cascade.move(down_speed);
  pros::delay(120);
  elapsed_ms += 120;

  while (elapsed_ms < timeout_ms) {
    double pos = Cascade_Tracking.get_position();
    double vel = std::fabs(Cascade_Tracking.get_actual_velocity());

    // Pozisyon 0'a indiğinde veya takılıp hızı durma noktasına geldiğinde durdur
    if (pos <= 0 || (elapsed_ms > 300 && vel < 3.0)) {
      break;
    }

    pros::delay(20);
    elapsed_ms += 20;
  }

  Cascade.brake();
}

void disabled() {
  lower_arm_to_bottom();
}

void competition_initialize() {}

void autonomous() {
  chassis.pid_targets_reset();
  chassis.drive_imu_reset();
  chassis.drive_sensor_reset();
  chassis.odom_xyt_set(0_in, 0_in, 0_deg);
  chassis.drive_brake_set(MOTOR_BRAKE_HOLD);

  // Ekranda o an hangi sayfa görünüyorsa (auton_page_current) kesin olarak onu çalıştırır
  if (ez::as::auton_selector.auton_count > 0) {
    ez::as::auton_selector.Autons[ez::as::auton_selector.auton_page_current].auton_call();
  }
}

void screen_print_tracker(ez::tracking_wheel* tracker, std::string name, int line) {
  std::string tracker_value = "", tracker_width = "";
  if (tracker != nullptr) {
    tracker_value = name + " tracker: " + util::to_string_with_precision(tracker->get());
    tracker_width = "  width: " + util::to_string_with_precision(tracker->distance_to_center_get());
  }
  ez::screen_print(tracker_value + tracker_width, line);
}

void ez_screen_task() {
  while (true) {
    if (!pros::competition::is_connected()) {
      if (chassis.odom_enabled() && !chassis.pid_tuner_enabled()) {
        if (ez::as::page_blank_is_on(0)) {
          ez::screen_print("x: " + util::to_string_with_precision(chassis.odom_x_get()) +
                               "\ny: " + util::to_string_with_precision(chassis.odom_y_get()) +
                               "\na: " + util::to_string_with_precision(chassis.odom_theta_get()),
                           1);

          screen_print_tracker(chassis.odom_tracker_left, "l", 4);
          screen_print_tracker(chassis.odom_tracker_right, "r", 5);
          screen_print_tracker(chassis.odom_tracker_back, "b", 6);
          screen_print_tracker(chassis.odom_tracker_front, "f", 7);
        }
      }
    } else {
      if (ez::as::page_blank_amount() > 0)
        ez::as::page_blank_remove_all();
    }

    pros::delay(ez::util::DELAY_TIME);
  }
}
pros::Task ezScreenTask(ez_screen_task);

bool auton_triggered = false;
bool disableCascadeLimitTask = false;  // Cascade limit task'ını devre dışı bırakmak için

void ez_template_extras() {
  if (!pros::competition::is_connected()) {
    if (master.get_digital_new_press(DIGITAL_X))
      chassis.pid_tuner_toggle();

    // DOWN + B basılı tutulduğu an otonomu 1 kez tetikler
    if (master.get_digital(DIGITAL_DOWN) && master.get_digital(DIGITAL_B)) {
      if (!auton_triggered) {
        auton_triggered = true;
        pros::motor_brake_mode_e_t preference = chassis.drive_brake_get();
        autonomous();
        chassis.drive_brake_set(preference);
      }
    } else {
      auton_triggered = false;
    }

    if (master.get_digital(DIGITAL_DOWN) && master.get_digital(DIGITAL_A)) {
      lower_arm_to_bottom();
    }

    if (master.get_digital(DIGITAL_X) && master.get_digital(DIGITAL_Y)) {
      disableCascadeLimitTask = true;
    } else {
      disableCascadeLimitTask = false;
    }

    chassis.pid_tuner_iterate();
  } else {
    if (chassis.pid_tuner_enabled())
      chassis.pid_tuner_disable();
  }

  // Kumandadan SAĞ ok tuşuna basınca sonraki otonom sayfasına geç
  if (master.get_digital_new_press(DIGITAL_RIGHT)) {
    ez::as::auton_selector.auton_page_current++;
    if (ez::as::auton_selector.auton_page_current >= ez::as::auton_selector.auton_count) {
      ez::as::auton_selector.auton_page_current = 0;  // Sona gelince başa sar
    }
    ez::as::auton_selector.selected_auton_print();
    print_selected_auton_to_controller();
  }

  // Kumandadan SOL ok tuşuna basınca önceki otonom sayfasına dön
  if (master.get_digital_new_press(DIGITAL_LEFT)) {
    ez::as::auton_selector.auton_page_current--;
    if (ez::as::auton_selector.auton_page_current < 0) {
      ez::as::auton_selector.auton_page_current = ez::as::auton_selector.auton_count - 1;  // Baştayken sona sar
    }
    ez::as::auton_selector.selected_auton_print();
    print_selected_auton_to_controller();
  }
}

void opcontrol() {
  chassis.drive_brake_set(MOTOR_BRAKE_COAST);

  while (true) {
    // Yarışma kontrolcüsü bağlıyken kumanda modu biterse döngüden çık
    if (pros::competition::is_connected() && !pros::competition::is_autonomous()) {
      if (pros::competition::is_disabled()) {
        break;
      }
    }

    // İstersen kumandadan manuel çıkış tuşu (örneğin UP + A) ile de döngüden çıkabilirsin
    if (master.get_digital(DIGITAL_UP) && master.get_digital(DIGITAL_A)) {
      break;
    }

    ez_template_extras();

    const int turn_deadband = 10;
    const int drive_deadband = 10;
    const double kP_heading = 1.0;
    const int max_correction = 35;

    static double target_heading_deg = 0.0;
    static bool holding_heading = false;

    int forward_input = master.get_analog(ANALOG_LEFT_Y);
    int turn_input = master.get_analog(ANALOG_RIGHT_X);

    chassis.opcontrol_arcade_standard(ez::SPLIT);

    if (std::abs(turn_input) <= turn_deadband && std::abs(forward_input) > drive_deadband) {
      if (!holding_heading) {
        target_heading_deg = chassis.odom_theta_get();
        holding_heading = true;
      }

      double error_deg = target_heading_deg - chassis.odom_theta_get();
      int correction = static_cast<int>(error_deg * kP_heading);

      if (correction > max_correction) correction = max_correction;
      if (correction < -max_correction) correction = -max_correction;

      if (forward_input > drive_deadband) {
        // İleri gidişte mevcut çalışan davranış
        chassis.drive_set(forward_input + correction, forward_input - correction);
      } else {
        // Geri gidişte: sapma artarsa correction işaretini ters çevir (-correction yerine +correction)
        chassis.drive_set(forward_input - correction, forward_input + correction);
      }
    } else {
      holding_heading = false;
    }

    if (master.get_digital(DIGITAL_L1)) {
      if (disableCascadeLimitTask || Cascade_Tracking.get_position() < 5500) {
        Cascade.move(127);
      } else {
        Cascade.brake();
      }
    } else if (master.get_digital(DIGITAL_L2)) {
      if (disableCascadeLimitTask || Cascade_Tracking.get_position() > 0) {
        Cascade.move(-96);
      } else {
        Cascade.brake();
      }
    } else {
      Cascade.brake();
    }

    if (master.get_digital(DIGITAL_R1)) {
      Toggle.move(127);
    } else {
      Toggle.brake();
    }

    if (master.get_digital(DIGITAL_A)) {
      chassis.opcontrol_speed_max_set(63);
    } else if (master.get_digital(DIGITAL_B)) {
      chassis.opcontrol_speed_max_set(127);
    }

    if (master.get_digital_new_press(DIGITAL_R2)) {
      claw_state = !claw_state;
      Claw.set_value(claw_state);
    }

    // Read final heading after the turn finishes
    double end_deg = chassis.odom_theta_get();

    master.print(0, 0, "End: %.1f deg", end_deg);

    pros::delay(ez::util::DELAY_TIME);
  }

  // Kumanda kontrol döngüsünden çıkıldığı an Cascade mekanizmasını aşağı indir
  lower_arm_to_bottom();
}
