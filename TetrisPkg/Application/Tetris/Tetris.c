/** @file
  UEFI Tetris - text-mode game for QEMU + OVMF.

  Copyright (c) 2026. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/UefiLib.h>
#include <Library/UefiApplicationEntryPoint.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BaseLib.h>

#define BOARD_W  10
#define BOARD_H  20
#define PIECE_N  7
#define CELL_EMPTY 0

typedef struct {
  INTN    X;
  INTN    Y;
  INTN    Rot;
  INTN    Type;
} PIECE;

STATIC EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL  *mOut;
STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL   *mIn;

STATIC UINT8    mBoard[BOARD_H][BOARD_W];
STATIC PIECE    mCur;
STATIC PIECE    mNext;
STATIC UINT32   mScore;
STATIC UINT32   mLines;
STATIC UINT32   mLevel;
STATIC BOOLEAN  mGameOver;
STATIC BOOLEAN  mPaused;
STATIC BOOLEAN  mQuit;
STATIC UINT32   mRng;

/* 7 pieces x 4 rotations x 4 cells x (dx, dy) */
STATIC CONST INT8  mShapes[PIECE_N][4][4][2] = {
  /* I */
  {
    {{ 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 }},
    {{ 2, 0 }, { 2, 1 }, { 2, 2 }, { 2, 3 }},
    {{ 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 2 }},
    {{ 1, 0 }, { 1, 1 }, { 1, 2 }, { 1, 3 }},
  },
  /* O */
  {
    {{ 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 }},
    {{ 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 }},
    {{ 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 }},
    {{ 1, 0 }, { 2, 0 }, { 1, 1 }, { 2, 1 }},
  },
  /* T */
  {
    {{ 0, 1 }, { 1, 1 }, { 2, 1 }, { 1, 0 }},
    {{ 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 1 }},
    {{ 0, 1 }, { 1, 1 }, { 2, 1 }, { 1, 2 }},
    {{ 1, 0 }, { 1, 1 }, { 1, 2 }, { 0, 1 }},
  },
  /* S */
  {
    {{ 1, 0 }, { 2, 0 }, { 0, 1 }, { 1, 1 }},
    {{ 1, 0 }, { 1, 1 }, { 2, 1 }, { 2, 2 }},
    {{ 1, 1 }, { 2, 1 }, { 0, 2 }, { 1, 2 }},
    {{ 0, 0 }, { 0, 1 }, { 1, 1 }, { 1, 2 }},
  },
  /* Z */
  {
    {{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 2, 1 }},
    {{ 2, 0 }, { 1, 1 }, { 2, 1 }, { 1, 2 }},
    {{ 0, 1 }, { 1, 1 }, { 1, 2 }, { 2, 2 }},
    {{ 1, 0 }, { 0, 1 }, { 1, 1 }, { 0, 2 }},
  },
  /* J */
  {
    {{ 0, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 }},
    {{ 1, 0 }, { 2, 0 }, { 1, 1 }, { 1, 2 }},
    {{ 0, 1 }, { 1, 1 }, { 2, 1 }, { 2, 2 }},
    {{ 1, 0 }, { 1, 1 }, { 0, 2 }, { 1, 2 }},
  },
  /* L */
  {
    {{ 2, 0 }, { 0, 1 }, { 1, 1 }, { 2, 1 }},
    {{ 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 2 }},
    {{ 0, 1 }, { 1, 1 }, { 2, 1 }, { 0, 2 }},
    {{ 0, 0 }, { 1, 0 }, { 1, 1 }, { 1, 2 }},
  },
};

STATIC CONST CHAR16  mPieceCh[] = L"IOTSZJL";

STATIC
UINT32
RandU32 (
  VOID
  )
{
  mRng = mRng * 1664525u + 1013904223u;
  return mRng;
}

STATIC
VOID
PutAt (
  IN UINTN   Column,
  IN UINTN   Row,
  IN CHAR16  *String
  )
{
  mOut->SetCursorPosition (mOut, Column, Row);
  mOut->OutputString (mOut, String);
}

STATIC
VOID
PutCharAt (
  IN UINTN   Column,
  IN UINTN   Row,
  IN CHAR16  Ch
  )
{
  CHAR16  Buf[2];

  Buf[0] = Ch;
  Buf[1] = 0;
  PutAt (Column, Row, Buf);
}

STATIC
VOID
U32ToStr (
  IN  UINT32  Value,
  OUT CHAR16  *Buf
  )
{
  CHAR16  Tmp[12];
  INTN    I;
  INTN    J;

  if (Value == 0) {
    Buf[0] = L'0';
    Buf[1] = 0;
    return;
  }

  I = 0;
  while ((Value > 0) && (I < 11)) {
    Tmp[I++] = (CHAR16)(L'0' + (Value % 10));
    Value   /= 10;
  }

  J = 0;
  while (I > 0) {
    Buf[J++] = Tmp[--I];
  }

  Buf[J] = 0;
}

STATIC
VOID
PutU32At (
  IN UINTN   Column,
  IN UINTN   Row,
  IN UINT32  Value
  )
{
  CHAR16  Buf[12];

  U32ToStr (Value, Buf);
  PutAt (Column, Row, Buf);
}

STATIC
BOOLEAN
PieceFits (
  IN INTN  Type,
  IN INTN  Rot,
  IN INTN  Ox,
  IN INTN  Oy
  )
{
  INTN  I;

  for (I = 0; I < 4; I++) {
    INTN  X = Ox + mShapes[Type][Rot][I][0];
    INTN  Y = Oy + mShapes[Type][Rot][I][1];

    if ((X < 0) || (X >= BOARD_W) || (Y >= BOARD_H)) {
      return FALSE;
    }

    if ((Y >= 0) && (mBoard[Y][X] != CELL_EMPTY)) {
      return FALSE;
    }
  }

  return TRUE;
}

STATIC
VOID
LockPiece (
  VOID
  )
{
  INTN  I;

  for (I = 0; I < 4; I++) {
    INTN  X = mCur.X + mShapes[mCur.Type][mCur.Rot][I][0];
    INTN  Y = mCur.Y + mShapes[mCur.Type][mCur.Rot][I][1];

    if ((Y >= 0) && (Y < BOARD_H) && (X >= 0) && (X < BOARD_W)) {
      mBoard[Y][X] = (UINT8)(mCur.Type + 1);
    }
  }
}

STATIC
UINT32
ClearLines (
  VOID
  )
{
  INTN    Y;
  INTN    X;
  INTN    Ny;
  UINT32  Cleared;

  Cleared = 0;
  for (Y = BOARD_H - 1; Y >= 0; Y--) {
    BOOLEAN  Full = TRUE;

    for (X = 0; X < BOARD_W; X++) {
      if (mBoard[Y][X] == CELL_EMPTY) {
        Full = FALSE;
        break;
      }
    }

    if (Full) {
      Cleared++;
      for (Ny = Y; Ny > 0; Ny--) {
        for (X = 0; X < BOARD_W; X++) {
          mBoard[Ny][X] = mBoard[Ny - 1][X];
        }
      }

      for (X = 0; X < BOARD_W; X++) {
        mBoard[0][X] = CELL_EMPTY;
      }

      Y++;
    }
  }

  return Cleared;
}

STATIC
VOID
ApplyLineScore (
  IN UINT32  Cleared
  )
{
  STATIC CONST UINT32  Mult[5] = { 0, 100, 300, 500, 800 };

  if (Cleared > 4) {
    Cleared = 4;
  }

  mScore += Mult[Cleared] * (mLevel + 1);
  mLines += Cleared;
  mLevel  = mLines / 10;
}

STATIC
VOID
SpawnFromNext (
  VOID
  )
{
  mCur      = mNext;
  mCur.X    = 3;
  mCur.Y    = -1;
  mCur.Rot  = 0;
  mNext.Type = (INTN)(RandU32 () % PIECE_N);
  mNext.Rot  = 0;
  mNext.X    = 0;
  mNext.Y    = 0;

  if (!PieceFits (mCur.Type, mCur.Rot, mCur.X, mCur.Y)) {
    mGameOver = TRUE;
  }
}

STATIC
VOID
ResetGame (
  VOID
  )
{
  SetMem (mBoard, sizeof (mBoard), 0);
  mScore    = 0;
  mLines    = 0;
  mLevel    = 0;
  mGameOver = FALSE;
  mPaused   = FALSE;
  mRng     ^= 0xA5A5A5A5u;
  if (mRng == 0) {
    mRng = 1;
  }

  mNext.Type = (INTN)(RandU32 () % PIECE_N);
  SpawnFromNext ();
}

STATIC
VOID
TryMove (
  IN INTN  Dx,
  IN INTN  Dy
  )
{
  if (PieceFits (mCur.Type, mCur.Rot, mCur.X + Dx, mCur.Y + Dy)) {
    mCur.X += Dx;
    mCur.Y += Dy;
  } else if (Dy > 0) {
    LockPiece ();
    ApplyLineScore (ClearLines ());
    SpawnFromNext ();
  }
}

STATIC
VOID
TryRotate (
  VOID
  )
{
  INTN  Nr;
  INTN  Kicks[5] = { 0, -1, 1, -2, 2 };
  INTN  I;

  Nr = (mCur.Rot + 1) & 3;
  for (I = 0; I < 5; I++) {
    if (PieceFits (mCur.Type, Nr, mCur.X + Kicks[I], mCur.Y)) {
      mCur.Rot  = Nr;
      mCur.X   += Kicks[I];
      return;
    }
  }
}

STATIC
VOID
HardDrop (
  VOID
  )
{
  while (PieceFits (mCur.Type, mCur.Rot, mCur.X, mCur.Y + 1)) {
    mCur.Y++;
    mScore += 2;
  }

  LockPiece ();
  ApplyLineScore (ClearLines ());
  SpawnFromNext ();
}

STATIC
UINTN
DropDelayUs (
  VOID
  )
{
  UINTN  Base = 800000;
  UINTN  Step = mLevel * 70000;

  if (Step >= Base - 100000) {
    return 100000;
  }

  return Base - Step;
}

STATIC
CHAR16
CellChar (
  IN UINT8  Value
  )
{
  if (Value == CELL_EMPTY) {
    return L'.';
  }

  return mPieceCh[Value - 1];
}

STATIC
VOID
DrawFrame (
  VOID
  )
{
  INTN   Y;
  INTN   X;
  INTN   I;
  UINTN  Ox = 2;
  UINTN  Oy = 2;
  CHAR16 Line[64];

  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_LIGHTCYAN, EFI_BACKGROUND_BLUE));
  PutAt (0, 0, L" UEFI BIOS TETRIS (EDK II TetrisPkg) ");

  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_WHITE, EFI_BACKGROUND_BLACK));
  PutAt (Ox, Oy, L"+--------------------+");

  for (Y = 0; Y < BOARD_H; Y++) {
    UINTN  P = 0;

    Line[P++] = L'|';
    for (X = 0; X < BOARD_W; X++) {
      BOOLEAN  OnPiece = FALSE;
      CHAR16   Ch;

      if (!mGameOver && !mPaused) {
        for (I = 0; I < 4; I++) {
          INTN  Px = mCur.X + mShapes[mCur.Type][mCur.Rot][I][0];
          INTN  Py = mCur.Y + mShapes[mCur.Type][mCur.Rot][I][1];

          if ((Px == X) && (Py == Y)) {
            OnPiece = TRUE;
            break;
          }
        }
      }

      if (OnPiece) {
        Ch = mPieceCh[mCur.Type];
      } else {
        Ch = CellChar (mBoard[Y][X]);
      }

      Line[P++] = Ch;
      Line[P++] = Ch;
    }

    Line[P++] = L'|';
    Line[P]   = 0;
    PutAt (Ox, Oy + 1 + (UINTN)Y, Line);
  }

  PutAt (Ox, Oy + 1 + BOARD_H, L"+--------------------+");

  PutAt (Ox + 24, Oy, L"SCORE");
  PutU32At (Ox + 24, Oy + 1, mScore);
  PutAt (Ox + 24, Oy + 3, L"LINES");
  PutU32At (Ox + 24, Oy + 4, mLines);
  PutAt (Ox + 24, Oy + 6, L"LEVEL");
  PutU32At (Ox + 24, Oy + 7, mLevel);

  PutAt (Ox + 24, Oy + 9, L"NEXT");
  {
    UINT8  Preview[4][4];

    SetMem (Preview, sizeof (Preview), 0);
    for (I = 0; I < 4; I++) {
      INTN  Px = mShapes[mNext.Type][0][I][0];
      INTN  Py = mShapes[mNext.Type][0][I][1];

      if ((Px >= 0) && (Px < 4) && (Py >= 0) && (Py < 4)) {
        Preview[Py][Px] = 1;
      }
    }

    for (Y = 0; Y < 4; Y++) {
      for (X = 0; X < 4; X++) {
        CHAR16  Ch = Preview[Y][X] ? mPieceCh[mNext.Type] : L'.';

        PutCharAt (Ox + 24 + (UINTN)X * 2, Oy + 10 + (UINTN)Y, Ch);
        PutCharAt (Ox + 25 + (UINTN)X * 2, Oy + 10 + (UINTN)Y, Preview[Y][X] ? Ch : L' ');
      }
    }
  }

  PutAt (Ox + 24, Oy + 15, L"Controls:");
  PutAt (Ox + 24, Oy + 16, L"A/D or arrows move");
  PutAt (Ox + 24, Oy + 17, L"W/Up rotate  S/Down soft");
  PutAt (Ox + 24, Oy + 18, L"Space hard drop  P pause");
  PutAt (Ox + 24, Oy + 19, L"R restart  Q quit");

  if (mPaused) {
    mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_YELLOW, EFI_BACKGROUND_BLACK));
    PutAt (Ox + 4, Oy + 10, L"== PAUSED ==");
    mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_WHITE, EFI_BACKGROUND_BLACK));
  }

  if (mGameOver) {
    mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_LIGHTRED, EFI_BACKGROUND_BLACK));
    PutAt (Ox + 3, Oy + 9, L" GAME OVER ");
    PutAt (Ox + 2, Oy + 10, L" Press R to retry ");
    mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_WHITE, EFI_BACKGROUND_BLACK));
  }
}

STATIC
BOOLEAN
ReadKey (
  OUT EFI_INPUT_KEY  *Key
  )
{
  return !EFI_ERROR (mIn->ReadKeyStroke (mIn, Key));
}

STATIC
VOID
HandleKey (
  IN EFI_INPUT_KEY  *Key
  )
{
  CHAR16  Ch   = Key->UnicodeChar;
  UINT16  Scan = Key->ScanCode;

  if ((Ch >= L'a') && (Ch <= L'z')) {
    Ch = (CHAR16)(Ch - L'a' + L'A');
  }

  if (mGameOver) {
    if (Ch == L'R') {
      ResetGame ();
    } else if (Ch == L'Q') {
      mQuit = TRUE;
    }

    return;
  }

  if (Ch == L'P') {
    mPaused = !mPaused;
    return;
  }

  if (mPaused) {
    return;
  }

  if ((Scan == SCAN_LEFT) || (Ch == L'A')) {
    TryMove (-1, 0);
  } else if ((Scan == SCAN_RIGHT) || (Ch == L'D')) {
    TryMove (1, 0);
  } else if ((Scan == SCAN_DOWN) || (Ch == L'S')) {
    TryMove (0, 1);
    mScore += 1;
  } else if ((Scan == SCAN_UP) || (Ch == L'W') || (Ch == L'X')) {
    TryRotate ();
  } else if (Ch == L' ') {
    HardDrop ();
  } else if (Ch == L'R') {
    ResetGame ();
  } else if (Ch == L'Q') {
    mQuit = TRUE;
  }
}

STATIC
VOID
ShowTitle (
  VOID
  )
{
  EFI_INPUT_KEY  Key;

  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_LIGHTCYAN, EFI_BACKGROUND_BLUE));
  mOut->ClearScreen (mOut);
  PutAt (8, 4, L"====================================");
  PutAt (8, 5, L"   UEFI BIOS Setup Utility");
  PutAt (8, 6, L"   Hidden Game: TETRIS (EDK II)");
  PutAt (8, 7, L"====================================");
  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_WHITE, EFI_BACKGROUND_BLUE));
  PutAt (8, 10, L"Arrow keys / WASD to play");
  PutAt (8, 11, L"Space = hard drop, P = pause");
  PutAt (8, 13, L"Click the QEMU window for keyboard");
  PutAt (8, 15, L"Press ENTER to start...");

  for ( ; ;) {
    if (ReadKey (&Key)) {
      if ((Key.UnicodeChar == CHAR_CARRIAGE_RETURN) || (Key.UnicodeChar == CHAR_LINEFEED)) {
        break;
      }
    }

    gBS->Stall (50000);
  }
}

/**
  UEFI application entry point.
**/
EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  UINTN  TickBudget;
  UINTN  Elapsed;
  UINTN  Slice;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  mOut = gST->ConOut;
  mIn  = gST->ConIn;

  mOut->EnableCursor (mOut, FALSE);
  mOut->Reset (mOut, FALSE);
  mIn->Reset (mIn, FALSE);

  mRng = 0xC0FFEEU ^ (UINT32)(UINTN)gST;

  ShowTitle ();
  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_WHITE, EFI_BACKGROUND_BLACK));
  mOut->ClearScreen (mOut);
  ResetGame ();

  TickBudget = DropDelayUs ();
  Elapsed    = 0;
  Slice      = 50000;
  mQuit      = FALSE;

  while (!mQuit) {
    EFI_INPUT_KEY  Key;

    while (ReadKey (&Key)) {
      HandleKey (&Key);
    }

    DrawFrame ();

    if (!mGameOver && !mPaused) {
      Elapsed += Slice;
      if (Elapsed >= TickBudget) {
        Elapsed    = 0;
        TryMove (0, 1);
        TickBudget = DropDelayUs ();
      }
    } else {
      Elapsed    = 0;
      TickBudget = DropDelayUs ();
    }

    gBS->Stall (Slice);
  }

  mOut->SetAttribute (mOut, EFI_TEXT_ATTR (EFI_LIGHTCYAN, EFI_BACKGROUND_BLUE));
  mOut->ClearScreen (mOut);
  PutAt (10, 10, L"Tetris exited. Reset the VM to play again.");
  gBS->Stall (2000000);
  return EFI_SUCCESS;
}
