//  _  ___  _   _____ _     _                 
// / |/ _ \/ | |_   _| |__ (_)_ __   __ _ ___ 
// | | | | | |   | | | '_ \| | '_ \ / _` / __|
// | | |_| | |   | | | | | | | | | | (_| \__ \.
// |_|\___/|_|   |_| |_| |_|_|_| |_|\__, |___/
//                                  |___/    
//
// Copyright (c) Jonathan P Dawson 2023
// filename: cordic.h
// description:
// License: MIT
//

/** @file cordic.h A CORDIC koordináta-átalakítás felülete. */
#ifndef CORDIC_H__
#define CORDIC_H__

#include <cstdint>

/** Előkészíti a CORDIC-forgatáshoz szükséges szög- és erősítéstáblázatot. */
void cordic_init();
/**
 * Komplex I/Q mintából közelítő amplitúdót és fázist számít.
 * @param i A komplex minta valós, I komponense.
 * @param q A komplex minta képzetes, Q komponense.
 * @param magnitude A számított amplitúdó kimenete.
 * @param phase A számított fázis kimenete; fél fordulat 32768 egységnek felel meg.
 */
void cordic_rectangular_to_polar(int16_t i, int16_t q, uint16_t &magnitude, int16_t &phase);

#endif
