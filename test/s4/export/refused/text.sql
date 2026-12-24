UPDATE definitions SET text=replace(text,':= 0',':= 1') WHERE hash=(SELECT hash FROM names WHERE module='left' AND name='pick');
