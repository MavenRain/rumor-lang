UPDATE definitions SET text = replace(text, 'concat', 'concat ') WHERE hash = (SELECT hash FROM names WHERE module = 'stored_part' AND name = 'mark');
