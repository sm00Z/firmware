<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 The sm00Z Authors -->

# 18. Import and export

**Open File** takes a codeplug or a file from another program. **Save** writes them. **Undo** takes a whole import back.

| File | Open | Save |
|---|---|---|
| sm00Z codeplug (.bin) | Yes | Yes |
| Backup of a radio with Baofeng's firmware (.zip, .bin), or Baofeng's codeplug (.data) | Yes: it is converted, and a list says what was left out | No |
| Full backup of a radio with sm00Z (.zip) | Yes: its codeplug | No |
| Codeplug of a TYT MD-380 or MD-UV380 with its original firmware | Yes: it is converted | No |
| RadioReference (CSV) | Yes, in the EZ Importer | No |
| A table of this editor (CSV), or seven tables (.zip): channels, zones, contacts, RX group lists, MDC units, APRS and DTMF contacts | Yes | Yes. Systems, priorities, scan lists, fire tones and settings are only in the .bin |
| CHIRP channel list (CSV) | Yes: the channels in a mode the radio receives are added, nothing is replaced | Yes, FM and air band. Transmitting is off in it |
| CHIRP image of a Baofeng UV-5R (.img) | Yes, the same | No |
| qdmr codeplug (YAML) | FM and DMR channels. **It replaces your channels, zones, contacts and lists** | Only FM and DMR channels: the editor says how many others it left out. Keep a .bin |

Check **Problems** after every import. sm00Z never transmits, whatever an imported channel says.

## From RadioReference

The editor reads what you copy from a RadioReference page. You need your own account there for some pages, and their terms say what you may do with the data: use it for yourself, and don't pass it on.

![Import from RadioReference](img/cps-form-rr.webp)

1. In a browser, open the county, agency or trunked system page.
2. Mark a table, or the whole page (Ctrl+A), and copy it (Ctrl+C).
3. In the editor choose **Talkgroups** or **Systems**, **Import from RadioReference…**, and paste into the **EZ Importer**.
4. Read what it found. It says what it skips and why.
5. Choose which categories come in, and the options, and import.

| What you paste | What you get |
|---|---|
| A frequency table | Channels, with a zone for each heading. Every mode the radio receives comes in: FM, AM, DMR, P25, NXDN, D-STAR, System Fusion and M17 |
| A talk group table | Contacts. Choose a system, and each talk group also gets a channel |
| A whole P25 system page | The system with its sites and control channels, talk groups, channels and zones |
| A DMR system page | Tier III, Connect Plus, or Capacity Plus of one site: one site at a time. What the page doesn't tell, such as channel numbers, can be filled in |
| A DMR system the radio can't follow | Its frequencies as plain channels to scan |

Talk groups that are always encrypted are left out, unless you untick **Skip encrypted talkgroups**. They would stay silent. Phase 2 talk groups are heard (experimental).

## With a spreadsheet

**Save**, **All Tables as CSV (.zip)** gives one file for each table. Change one in Excel and open it again. The first row must keep the column names. Rows are matched by number, then by name, and new ones are added. **If entries of your codeplug aren't in the file, the editor asks:** keep them, because the file holds only a part, or remove them, because you deleted them there. The editor says how many it added, changed and removed, and shows what it couldn't read.

## The editor without the program

**dm32-codeplug-editor-offline.zip** holds the editor as a page for Chrome or Edge. Unzip it and open the page. It works on files only: to read or write the radio, use sm00Z CPS. It is in English and Spanish, and has no Recovery.
