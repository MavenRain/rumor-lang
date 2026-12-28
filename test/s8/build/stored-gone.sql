DELETE FROM definitions WHERE hash = (SELECT hash FROM names WHERE module = 'stored_part' AND name = 'mark');
