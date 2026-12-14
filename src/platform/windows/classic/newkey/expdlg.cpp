/*------------------------------------------------------------------------------
UniKey - Vietnamese Keyboard for Windows
Copyright (C) 1998-2002 Pham Kim Long
Contact: longp@cslab.felk.cvut.cz

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
--------------------------------------------------------------------------------*/

#include "prehdr.h"
#include <windowsx.h>
#include "util.h"
#include "ExpDlg.h"

//------------------------------------------
int CExpandDialog::init(
		HINSTANCE hInst,
		LPCTSTR lpszTemplate,
		HWND hWndOwner, // parent window, could be NULL
		int nIDFrame,
		int nIDButton,
		int nIDFooter,
		LPCTSTR strExpand,
		LPCTSTR strContract,
		BOOL bAllowContract
		)
{
	CVirDialog::init(hInst, lpszTemplate, hWndOwner);
	_tcscpy(m_strExpand, strExpand);
	_tcscpy(m_strContract, strContract);
	m_nIDFrame = nIDFrame;
	m_nIDButton = nIDButton;
	m_nIDFooter = nIDFooter;
	m_bExpanded = TRUE;
	m_bAllowContract = bAllowContract;
	m_wasShown = FALSE;
	return TRUE;
}

//-------------------------------------------
void CExpandDialog::updateExpandStrings(LPCTSTR strExpand, LPCTSTR strContract)
{
	_tcscpy(m_strExpand, strExpand);
	_tcscpy(m_strContract, strContract);
	if (m_hWnd != NULL) {
		HWND wndCtrl = GetDlgItem(m_hWnd, m_nIDButton);
		if (wndCtrl != NULL) {
			SetWindowText(wndCtrl, m_bExpanded ? m_strContract : m_strExpand);
			InvalidateRect(wndCtrl, NULL, TRUE);
		}
	}
}

//-------------------------------------------
BOOL CExpandDialog::onDialogExpanding(BOOL /*bExpanded*/) 
{
	return (TRUE);
}

//-------------------------------------------
void CExpandDialog::onDialogExpanded(BOOL /*bExpanded*/) 
{
	return;
}


//-------------------------------------------
BOOL CExpandDialog::onInitDialog() 
{
	CVirDialog::onInitDialog();

	m_savedCtrlCount = 0;
	m_wasShown = FALSE;

	HWND wndCtrl = GetDlgItem(m_hWnd, m_nIDFrame);
	if (wndCtrl) ShowWindow(wndCtrl, SW_HIDE);
	wndCtrl = GetDlgItem(m_hWnd, m_nIDFooter);
	if (wndCtrl) ShowWindow(wndCtrl, SW_HIDE);
	wndCtrl = GetDlgItem(m_hWnd, m_nIDButton);
	if (wndCtrl) SetWindowText(wndCtrl, m_bExpanded ? m_strContract : m_strExpand);

	return TRUE;
}


//-------------------------------------------
BOOL CExpandDialog::onCommand(WPARAM wParam, LPARAM lParam) 
{
	HWND hwndCtl;
	int id;
	UINT codeNotify;

	// crack the WM_COMMAND message
	id = GET_WM_COMMAND_ID(wParam,lParam);
	hwndCtl = GET_WM_COMMAND_HWND(wParam,lParam);
	codeNotify = GET_WM_COMMAND_CMD(wParam,lParam);
	
	// if the "Advanced" button was clicked, then call the 
	// message handler.
	if ((id == m_nIDButton) && (codeNotify==BN_CLICKED))
	{
		onClickAdvanced();
	}

	return CVirDialog::onCommand(wParam, lParam);
}


//-------------------------------------------
void CExpandDialog::onClickAdvanced() 
{
	expand(!m_bExpanded);
}


//-------------------------------------------
BOOL CExpandDialog::expand(BOOL bExpand)
{
	BOOL bShouldExpand;

	if (bExpand == m_bExpanded && m_wasShown) return TRUE;

	bShouldExpand = onDialogExpanding(m_bExpanded);

	if (bShouldExpand)
	{
		expandBox(bExpand);
		onDialogExpanded(m_bExpanded);
	}

	return (m_bExpanded == bExpand);
}


//-------------------------------------------
void CExpandDialog::expandBox(BOOL fExpand)
{
	HWND wndCtrl = GetDlgItem(m_hWnd, m_nIDButton);
	HWND wndDefaultBox = GetDlgItem(m_hWnd, m_nIDFrame);
	HWND wndFooter = GetDlgItem(m_hWnd, m_nIDFooter);

	if (wndCtrl == NULL || wndDefaultBox == NULL || wndFooter == NULL)
		return;

	// Lock visual updates to avoid flickering and visual jump
	SendMessage(m_hWnd, WM_SETREDRAW, FALSE, 0);

	// First-time initialization: record full expanded dimensions and cache original child positions
	if (!m_wasShown)
	{
		m_wasShown = TRUE;

		RECT rcWnd;
		GetWindowRect(m_hWnd, &rcWnd);
		m_tsize.cx = rcWnd.right - rcWnd.left;
		m_tsize.cy = rcWnd.bottom - rcWnd.top;

		RECT rcDefaultBox, rcFooter;
		GetWindowRect(wndDefaultBox, &rcDefaultBox);
		GetWindowRect(wndFooter, &rcFooter);

		m_savedCtrlCount = 0;
		HWND child = GetTopWindow(m_hWnd);
		for (; child != NULL && m_savedCtrlCount < 64; child = GetWindow(child, GW_HWNDNEXT))
		{
			if (child == wndDefaultBox || child == wndFooter)
				continue;

			RECT rcChild, rcIntersect;
			GetWindowRect(child, &rcChild);

			CtrlPos &cp = m_savedCtrls[m_savedCtrlCount];
			cp.hWnd = child;

			// Convert to client coordinates of the dialog
			POINT ptTopLeft = { rcChild.left, rcChild.top };
			POINT ptBottomRight = { rcChild.right, rcChild.bottom };
			ScreenToClient(m_hWnd, &ptTopLeft);
			ScreenToClient(m_hWnd, &ptBottomRight);
			cp.rcOrig.left = ptTopLeft.x;
			cp.rcOrig.top = ptTopLeft.y;
			cp.rcOrig.right = ptBottomRight.x;
			cp.rcOrig.bottom = ptBottomRight.y;

			// Determine classification:
			// 1. Is it inside default upper box?
			if (IntersectRect(&rcIntersect, &rcChild, &rcDefaultBox)) {
				cp.isFooter = FALSE;
				cp.isMiddle = FALSE;
			}
			// 2. Is it inside or overlapping the footer box?
			else if (IntersectRect(&rcIntersect, &rcChild, &rcFooter)) {
				cp.isFooter = TRUE;
				cp.isMiddle = FALSE;
			}
			// 3. Otherwise, it is an advanced middle option
			else {
				cp.isFooter = FALSE;
				cp.isMiddle = TRUE;
			}

			m_savedCtrlCount++;
		}
	}

	RECT rcWnd, rcDefaultBox, rcFooter;
	GetWindowRect(m_hWnd, &rcWnd);
	GetWindowRect(wndDefaultBox, &rcDefaultBox);
	GetWindowRect(wndFooter, &rcFooter);

	// Difference in Y to shift the footer up when contracted
	int dyContract = rcFooter.top - rcDefaultBox.bottom;

	// Reposition each cached control based on original coordinates
	for (int i = 0; i < m_savedCtrlCount; i++)
	{
		const CtrlPos &cp = m_savedCtrls[i];
		if (!IsWindow(cp.hWnd)) continue;

		if (cp.isFooter)
		{
			int targetY = fExpand ? cp.rcOrig.top : (cp.rcOrig.top - dyContract);
			SetWindowPos(cp.hWnd, NULL,
				cp.rcOrig.left,
				targetY,
				0, 0,
				SWP_NOZORDER | SWP_NOSIZE | SWP_NOACTIVATE);
			ShowWindow(cp.hWnd, SW_SHOW);
		}
		else if (cp.isMiddle)
		{
			ShowWindow(cp.hWnd, fExpand ? SW_SHOW : SW_HIDE);
		}
		// Default box controls stay put and visible
	}

	if (!fExpand)
	{
		// Contract dialog window height
		int contractedHeight = (rcDefaultBox.bottom - rcWnd.top) + (rcFooter.bottom - rcFooter.top) + 8;
		SetWindowPos(m_hWnd, NULL, 0, 0,
			rcWnd.right - rcWnd.left,
			contractedHeight,
			SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);

		SetWindowText(wndCtrl, m_strExpand);
		m_bExpanded = FALSE;
	}
	else
	{
		// Expand dialog window back to original size
		SetWindowPos(m_hWnd, NULL, 0, 0,
			m_tsize.cx,
			m_tsize.cy,
			SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);

		if (m_bAllowContract) {
			SetWindowText(wndCtrl, m_strContract);
		}
		m_bExpanded = TRUE;
	}

	ShowWindow(wndDefaultBox, SW_HIDE);
	ShowWindow(wndFooter, SW_HIDE);

	// Re-enable drawing and perform single clean repaint
	SendMessage(m_hWnd, WM_SETREDRAW, TRUE, 0);
	RedrawWindow(m_hWnd, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE | RDW_ALLCHILDREN);
}
