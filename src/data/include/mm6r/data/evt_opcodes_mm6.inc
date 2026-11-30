// The opcodes of MM6 map scripts (*.evt): MM6R_EVT_OP(code, name, args,
// text, verified).
//
//   args      bytes of fixed arguments
//   text      the fixed arguments are followed by a NUL-terminated name
//   verified  1: the meaning is checked against the original game; 0: the
//             meaning is assumed (the argument sizes are checked on every
//             script of every map either way, 03-data-formats.md)
//
// The names describe what the opcode is taken to do; unknown ones are named
// by their code. Include this file with MM6R_EVT_OP defined.

MM6R_EVT_OP(1, Exit, 1, 0, 0)
MM6R_EVT_OP(2, SpeakInHouse, 4, 0, 0)
MM6R_EVT_OP(3, PlaySound, 12, 0, 0)
MM6R_EVT_OP(4, Hint, 1, 0, 0)
MM6R_EVT_OP(5, MazeInfo, 1, 0, 0)
MM6R_EVT_OP(6, MoveToMap, 26, 1, 0)
MM6R_EVT_OP(7, OpenChest, 1, 0, 0)
MM6R_EVT_OP(8, FaceExpression, 2, 0, 0)
MM6R_EVT_OP(9, DamagePlayer, 6, 0, 0)
MM6R_EVT_OP(10, SetSnow, 2, 0, 0)
MM6R_EVT_OP(11, SetTexture, 4, 1, 0)
MM6R_EVT_OP(12, SetTextureOutdoors, 8, 1, 0)
MM6R_EVT_OP(13, SetSprite, 5, 1, 0)
MM6R_EVT_OP(14, Compare, 6, 0, 0)
MM6R_EVT_OP(15, SetDoorState, 2, 0, 0)
MM6R_EVT_OP(16, Add, 5, 0, 0)
MM6R_EVT_OP(17, Subtract, 5, 0, 0)
MM6R_EVT_OP(18, Set, 5, 0, 0)
MM6R_EVT_OP(19, SummonMonsters, 15, 0, 0)
MM6R_EVT_OP(20, Op20, 5, 0, 0)
MM6R_EVT_OP(21, CastSpell, 27, 0, 0)
MM6R_EVT_OP(22, SpeakNpc, 4, 0, 0)
MM6R_EVT_OP(23, SetFaceBit, 9, 0, 0)
MM6R_EVT_OP(24, SetFaceBitOutdoors, 13, 0, 0)
MM6R_EVT_OP(25, RandomGoTo, 6, 0, 0)
MM6R_EVT_OP(26, Question, 13, 0, 0)
MM6R_EVT_OP(27, Op27, 2, 0, 0)
MM6R_EVT_OP(28, Op28, 1, 0, 0)
MM6R_EVT_OP(29, StatusText, 4, 0, 0)
MM6R_EVT_OP(30, ShowMessage, 4, 0, 0)
MM6R_EVT_OP(31, SetTimer, 10, 0, 0)
MM6R_EVT_OP(32, SetLight, 5, 0, 0)
MM6R_EVT_OP(33, WaitForKey, 1, 0, 0)
MM6R_EVT_OP(34, SummonObject, 22, 0, 0)
MM6R_EVT_OP(35, ForPlayer, 1, 0, 0)
MM6R_EVT_OP(36, GoTo, 1, 0, 0)
MM6R_EVT_OP(37, OnLoadMap, 1, 0, 0)
MM6R_EVT_OP(38, OnLongTimer, 10, 0, 0)
MM6R_EVT_OP(39, SetNpcTopic, 9, 0, 0)
MM6R_EVT_OP(40, MoveNpc, 8, 0, 0)
MM6R_EVT_OP(41, GiveItem, 6, 0, 0)
MM6R_EVT_OP(42, ChangeEvent, 4, 0, 0)
MM6R_EVT_OP(43, CheckSkill, 7, 0, 0)
