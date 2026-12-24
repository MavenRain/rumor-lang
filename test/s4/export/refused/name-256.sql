UPDATE names SET name='n0'||hex(zeroblob(127)) WHERE module='loop' AND name='three';
