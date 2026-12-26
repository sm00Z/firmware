<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 18. Import and export

**Open File** takes a codeplug or a file from another program. **Save** writes them. **Undo** takes a whole import back.

| File | Open | Save |
|---|---|---|
| sm00Z codeplug (.bin) | Yes | Yes |
| Backup of a radio with Baofeng's firmware (.zip, .bin), or Baofeng's codeplug (.data) | Yes: it is converted, and a list says what was left out | No |
| A table of this editor (CSV), or all tables (.zip) | Yes | Yes |
| CHIRP channel list (CSV) | Yes: it replaces channels and zones. FM only | Yes, FM only |
| qdmr codeplug (YAML) | Yes | Yes |

Check **Problems** after every import. Imported channels are receive only.

## From RadioReference

The editor reads what you copy from a RadioReference page. You need your own account there for some pages, and their terms say what you may do with the data: use it for yourself, and don't pass it on.

![Import from RadioReference](img/cps-form-rr.webp)

1. In a browser, open the county, agency or trunked system page.
2. Mark a table, or the whole page (Ctrl+A), and copy it (Ctrl+C).
3. In the editor choose **Talkgroups**, **Import from RadioReference…**, and paste into the **EZ Importer**.
4. Read what it found. It says what it skips and why.
5. Choose the options and import.

| What you paste | What you get |
|---|---|
| A frequency table | Channels, with a zone for each heading |
| A talk group table | Contacts |
| A whole P25 system page | The system with its sites and control channels, talk groups, channels and zones |

Encrypted talk groups are added, but stay silent. Phase II talk groups can't be heard.

## With a spreadsheet

**Save**, **All Tables as CSV (.zip)** gives one file for each table. Change one in Excel and open it again. The first row must keep the column names. Rows with a number that exists are changed, others are added. The editor shows what it couldn't read.

## The editor without the program

**dm32-codeplug-editor-offline.zip** holds the editor as a page for Chrome or Edge. Unzip it and open the page. It has no Recovery.
